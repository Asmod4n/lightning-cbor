#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace
{

using std::chrono::sys_seconds;
using std::chrono::year_month_day;
using std::chrono::year;
using std::chrono::month;
using std::chrono::day;

enum class small : std::uint8_t { zero, one, last = 255 };
enum class wide : std::int64_t { least = std::numeric_limits<std::int64_t>::min(), minus = -1, most = std::numeric_limits<std::int64_t>::max() };
enum unscoped : std::int16_t { low = -300, high = 300 };

struct visit {
    small kind;
    sys_seconds at;
    year_month_day on;
    std::optional<year_month_day> until;
    bool operator==(const visit &) const = default;
};
struct stay {
    std::uint32_t nights;
    bool operator==(const stay &) const = default;
};

template <class T> constexpr bool the_value_comes_back(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T read{};
    auto r = cbor::structs::decode(encoded, read);
    return r && r.offset == encoded.size() && read == value;
}

// The compiler runs the write and the read of each new type, so neither reads or writes outside of its bytes.

}
CBOR_DEFINE_TYPE(stay, 3501);
namespace
{

static_assert(the_value_comes_back(small::last) && the_value_comes_back(wide::least) && the_value_comes_back(wide::most));
static_assert(the_value_comes_back(low) && the_value_comes_back(high));
static_assert(the_value_comes_back(sys_seconds{std::chrono::seconds{std::numeric_limits<std::int64_t>::min()}}));
static_assert(the_value_comes_back(sys_seconds{std::chrono::seconds{std::numeric_limits<std::int64_t>::max()}}));
static_assert(the_value_comes_back(year_month_day{year::min() / month{1} / day{1}}));
static_assert(the_value_comes_back(year_month_day{year::max() / month{12} / day{31}}));
static_assert(the_value_comes_back(year{2024} / month{2} / day{29}));

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The head of the tag of T as the library writes it: the bytes of an item of T before its content, which the
// library writes as the item of Content.
template <class T, class Content> std::vector<std::byte> tag_head_of(const T &value, const Content &content)
{
    std::vector<std::byte> item = encoded(value);
    item.resize(item.size() - encoded(content).size());
    return item;
}

template <class Content> std::vector<std::byte> under_tag_one(const Content &content)
{
    std::vector<std::byte> item = tag_head_of(sys_seconds{}, std::int64_t{0});
    item.append_range(encoded(content));
    return item;
}

template <class Content> std::vector<std::byte> under_tag_one_hundred(const Content &content)
{
    std::vector<std::byte> item = tag_head_of(year{1970} / month{1} / day{1}, std::int32_t{0});
    item.append_range(encoded(content));
    return item;
}

const example &the_example(const std::string &diagnostic)
{
    static const std::vector<example> examples = examples_of_appendix_a();
    for (const example &row : examples)
        if (row.diagnostic == diagnostic)
            return row;
    throw std::logic_error("no example " + diagnostic);
}

}

// RFC 8949, Appendix A, gives three items of a time. Tag 1 with an integer is that point in time; tag 1 with a
// fraction is finer than whole seconds and is refused; tag 0 is a text and another type.
TEST_CASE("a sys_seconds reads the examples of tag 1 in Appendix A of RFC 8949")
{
    sys_seconds at{};
    auto of_the_integer = cbor::structs::decode(the_example("1(1363896240)").encoded, at);
    REQUIRE(of_the_integer);
    CHECK(at == sys_seconds{std::chrono::seconds{1363896240}});
    CHECK(at == std::chrono::sys_days{year{2013} / month{3} / day{21}} + std::chrono::hours{20} + std::chrono::minutes{4});

    const std::vector<std::byte> &with_a_fraction = the_example("1(1363896240.5)").encoded;
    auto of_the_fraction = cbor::structs::decode(with_a_fraction, at);
    CHECK(of_the_fraction.ec == cbor::errc::result_out_of_range);
    CHECK(of_the_fraction.offset == tag_head_of(sys_seconds{}, std::int64_t{0}).size());
    CHECK(at == sys_seconds{});

    auto of_the_text = cbor::structs::decode(the_example("0(\"2013-03-21T20:04:00Z\")").encoded, at);
    CHECK(of_the_text.ec == cbor::errc::incorrect_type);
    CHECK(of_the_text.offset == 0);
}

// RFC 8943, section 1.1.1, Table 1 gives two dates with their counts of days. The library writes tag 100 with
// that count: the count is read back from the content, and the date from the item.
TEST_CASE("a year_month_day is the count of days of the examples of RFC 8943")
{
    const std::pair<year_month_day, std::int32_t> examples[]{{year{1940} / month{10} / day{9}, -10676},
                                                            {year{1980} / month{12} / day{8}, 3994}};
    for (const auto &[date, days] : examples) {
        CHECK(encoded(date) == under_tag_one_hundred(days));
        year_month_day read{};
        auto r = cbor::structs::decode(under_tag_one_hundred(days), read);
        REQUIRE(r);
        CHECK(read == date);
    }
}

// The declaration of decode says: tag 1 with an integer of any width, or a floating-point number with no fraction.
TEST_CASE("a sys_seconds takes an integer of each width and a float with no fraction")
{
    sys_seconds at{};
    REQUIRE(cbor::structs::decode(under_tag_one(std::uint8_t{200}), at));
    CHECK(at.time_since_epoch().count() == 200);
    REQUIRE(cbor::structs::decode(under_tag_one(std::uint16_t{60000}), at));
    CHECK(at.time_since_epoch().count() == 60000);
    REQUIRE(cbor::structs::decode(under_tag_one(std::uint32_t{4000000000}), at));
    CHECK(at.time_since_epoch().count() == 4000000000);
    REQUIRE(cbor::structs::decode(under_tag_one(std::int8_t{-5}), at));
    CHECK(at.time_since_epoch().count() == -5);
    REQUIRE(cbor::structs::decode(under_tag_one(1363896240.0), at));
    CHECK(at.time_since_epoch().count() == 1363896240);
    REQUIRE(cbor::structs::decode(under_tag_one(-86400.0F), at));
    CHECK(at.time_since_epoch().count() == -86400);
    REQUIRE(cbor::structs::decode(under_tag_one(-0.0), at));
    CHECK(at.time_since_epoch().count() == 0);

    // The bounds of the 64 bits: two to the 63 is one past the end, and minus two to the 63 is the least value.
    constexpr double two_to_the_63 = 9223372036854775808.0;
    REQUIRE(cbor::structs::decode(under_tag_one(-two_to_the_63), at));
    CHECK(at.time_since_epoch().count() == std::numeric_limits<std::int64_t>::min());
    REQUIRE(cbor::structs::decode(under_tag_one(std::nextafter(two_to_the_63, 0.0)), at));
    CHECK(at.time_since_epoch().count() == 9223372036854774784);
    for (const double refused : {two_to_the_63, std::nextafter(-two_to_the_63, -std::numeric_limits<double>::infinity()), 0.5,
                                 std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
                                 -std::numeric_limits<double>::infinity()}) {
        at = sys_seconds{std::chrono::seconds{7}};
        auto r = cbor::structs::decode(under_tag_one(refused), at);
        CHECK(r.ec == cbor::errc::result_out_of_range);
        CHECK(at == sys_seconds{});
    }
    auto of_a_great_integer = cbor::structs::decode(under_tag_one(std::uint64_t{1} << 63), at);
    CHECK(of_a_great_integer.ec == cbor::errc::result_out_of_range);

    // Another content and another tag are another type, each at its own place.
    auto of_a_text = cbor::structs::decode(under_tag_one(std::string{"now"}), at);
    CHECK(of_a_text.ec == cbor::errc::incorrect_type);
    CHECK(of_a_text.offset == tag_head_of(sys_seconds{}, std::int64_t{0}).size());
    auto of_a_date = cbor::structs::decode(under_tag_one_hundred(std::int32_t{1}), at);
    CHECK(of_a_date.ec == cbor::errc::incorrect_type);
    CHECK(of_a_date.offset == 0);
    auto of_no_tag = cbor::structs::decode(encoded(std::int64_t{1}), at);
    CHECK(of_no_tag.ec == cbor::errc::incorrect_type);
}

// A count of days outside the dates that the type holds would give a wrong year, so it is refused.
TEST_CASE("a year_month_day refuses a count of days outside its years")
{
    const std::int64_t least = std::chrono::sys_days{year::min() / month{1} / day{1}}.time_since_epoch().count();
    const std::int64_t greatest = std::chrono::sys_days{year::max() / month{12} / day{31}}.time_since_epoch().count();
    year_month_day on{};
    REQUIRE(cbor::structs::decode(under_tag_one_hundred(least), on));
    CHECK(on == year::min() / month{1} / day{1});
    REQUIRE(cbor::structs::decode(under_tag_one_hundred(greatest), on));
    CHECK(on == year::max() / month{12} / day{31});
    for (const std::int64_t refused : {least - 1, greatest + 1, std::numeric_limits<std::int64_t>::min(),
                                       std::numeric_limits<std::int64_t>::max()}) {
        auto r = cbor::structs::decode(under_tag_one_hundred(refused), on);
        CHECK(r.ec == cbor::errc::result_out_of_range);
        CHECK(on == year_month_day{});
    }
    auto of_a_float = cbor::structs::decode(under_tag_one_hundred(1.0), on);
    CHECK(of_a_float.ec == cbor::errc::incorrect_type);
}

// The declaration of encode says that it throws for a date that is no date, and that the destination then holds
// what it held before; the same for a span, which gets no result.
TEST_CASE("encode throws for a date that is no date of the calendar and leaves the destination as it was")
{
    const visit with_no_date{small::one, sys_seconds{}, year{2023} / month{2} / day{30}, std::nullopt};
    std::vector<std::byte> bytes = encoded(small::one);
    const std::vector<std::byte> as_they_were = bytes;
    CHECK_THROWS_AS(cbor::structs::encode(bytes, with_no_date), std::invalid_argument);
    CHECK(bytes == as_they_were);
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(static_cast<void>(cbor::structs::encode(std::span{fixed}, with_no_date)), std::invalid_argument);
}

// An enumeration is the item of its underlying type. The declaration of decode says that every value of that
// type is taken, also one that is no enumerator, and a value outside of the type is out of range.
TEST_CASE("an enumeration is read and written as its underlying type")
{
    CHECK(encoded(small::last) == encoded(std::uint8_t{255}));
    CHECK(encoded(wide::minus) == encoded(std::int64_t{-1}));
    CHECK(encoded(low) == encoded(std::int16_t{-300}));
    small kind{};
    REQUIRE(cbor::structs::decode(encoded(std::uint8_t{7}), kind));
    CHECK(std::to_underlying(kind) == 7);
    auto too_great = cbor::structs::decode(encoded(std::uint16_t{256}), kind);
    CHECK(too_great.ec == cbor::errc::result_out_of_range);
    auto another_type = cbor::structs::decode(encoded(std::string{"one"}), kind);
    CHECK(another_type.ec == cbor::errc::incorrect_type);
    CHECK(kind == small{});
}

// Each new type stands where a data item stands: as a member, as a key and a value of a map, in a std::optional,
// in a std::vector, and as the leaf of a path.
TEST_CASE("an enumeration, a time and a date stand where a data item stands")
{
    const visit one{small::last, sys_seconds{std::chrono::seconds{-1}}, year{1999} / month{12} / day{31},
                    year{2000} / month{1} / day{1}};
    const visit other{small::zero, sys_seconds{}, year{1970} / month{1} / day{1}, std::nullopt};
    CHECK(the_value_comes_back(one));
    CHECK(the_value_comes_back(std::vector<visit>{one, other, one}));
    CHECK(the_value_comes_back(std::map<small, sys_seconds>{{small::one, sys_seconds{std::chrono::seconds{5}}}}));
    CHECK(the_value_comes_back(std::map<year_month_day, wide>{{year{2001} / month{2} / day{3}, wide::most}}));

    const std::vector<std::byte> bytes = encoded(std::vector<visit>{other, one});
    year_month_day on{};
    REQUIRE(cbor::structs::at_path<"$[1].on">(bytes, on));
    CHECK(on == one.on);
    small kind{};
    REQUIRE(cbor::structs::at_path<"$[1].kind">(bytes, kind));
    CHECK(kind == small::last);
}

// Every cut of an item is an error at the end of the bytes, and the value is empty again.
TEST_CASE("a cut inside a time, a date or a struct of them is an error at its place")
{
    const visit one{small::one, sys_seconds{std::chrono::seconds{1700000000}}, year{2023} / month{11} / day{14}, std::nullopt};
    const std::vector<std::byte> whole = encoded(one);
    for (std::size_t kept = 0; kept < whole.size(); ++kept) {
        const std::vector<std::byte> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(kept));
        visit read = one;
        auto r = cbor::structs::decode(cut, read);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == kept);
        CHECK(read == visit{});
    }
}

// In a std::variant that its tag selects, a time is the alternative of tag 1 and a date the one of tag 100.
TEST_CASE("a time and a date are alternatives of a variant that the tag selects")
{
    using moment = std::variant<stay, sys_seconds, year_month_day>;
    CHECK(the_value_comes_back(moment{sys_seconds{std::chrono::seconds{12}}}));
    CHECK(the_value_comes_back(moment{year_month_day{year{2024} / month{2} / day{29}}}));
    CHECK(the_value_comes_back(moment{stay{3}}));
    moment read;
    REQUIRE(cbor::structs::decode(under_tag_one(2.0), read));
    CHECK(std::get<sys_seconds>(read).time_since_epoch().count() == 2);
    auto with_a_fraction = cbor::structs::decode(under_tag_one(2.5), read);
    CHECK(with_a_fraction.ec == cbor::errc::result_out_of_range);
    CHECK(with_a_fraction.offset == tag_head_of(sys_seconds{}, std::int64_t{0}).size());
}

namespace
{

// The head of tag 55799 of self-described CBOR (RFC 8949, section 3.4.6). A cbor::tagged_item does not take that
// number, so the head is the head of tag 55798 with one added to its last byte.
std::vector<std::byte> head_of_the_tag_of_self_described_cbor()
{
    std::vector<std::byte> head = tag_head_of(cbor::tagged_item<std::uint32_t, 55798>{7}, std::uint32_t{7});
    head.back() = static_cast<std::byte>(std::to_integer<unsigned>(head.back()) + 1);
    return head;
}

}

// The declaration of decode says that it passes tag 55799 of self-described CBOR at the start of the input and
// reads the item behind it. A peer can put the tag once or more. The result gives the size of the whole input,
// and an error behind the tag stands at its place in the whole input.
TEST_CASE("decode passes the tag of self-described CBOR at the start")
{
    const std::vector<std::byte> head = head_of_the_tag_of_self_described_cbor();
    std::vector<std::byte> once = head;
    once.append_range(encoded(std::uint32_t{7}));
    std::uint32_t value = 0;
    auto r = cbor::structs::decode(once, value);
    REQUIRE(r);
    CHECK(r.offset == once.size());
    CHECK(value == 7);

    std::vector<std::byte> twice = head;
    twice.append_range(once);
    value = 0;
    auto of_two_tags = cbor::structs::decode(twice, value);
    REQUIRE(of_two_tags);
    CHECK(of_two_tags.offset == twice.size());
    CHECK(value == 7);

    std::vector<std::byte> a_text = head;
    a_text.append_range(encoded(std::string{"a"}));
    value = 5;
    auto of_a_text = cbor::structs::decode(a_text, value);
    CHECK(of_a_text.ec == cbor::errc::incorrect_type);
    CHECK(of_a_text.offset == head.size());
    CHECK(value == 0);
}
