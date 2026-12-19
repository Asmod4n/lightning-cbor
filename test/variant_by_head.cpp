#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace
{

struct point {
    std::int64_t x = 0;
    std::int64_t y = 0;
    bool operator==(const point &) const = default;
};
// A struct with no tag is a map on the wire.
struct size {
    std::int64_t width = 0;
    std::int64_t height = 0;
    bool operator==(const size &) const = default;
};

}
CBOR_DEFINE_TYPE(point, 3301);

namespace
{

template <class T> constexpr std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// One alternative for each major type of RFC 8949, section 3.1, and for the simple values and floats of major
// type 7, section 3.3. No two of them take one head.
using any_item = std::variant<std::uint64_t, std::int64_t, std::vector<std::byte>, std::string, std::vector<std::string>,
                              size, point, bool, std::nullptr_t, double, cbor::simple_value>;

// The compiler writes and reads each alternative, and no cut of the bytes reads outside of them.
constexpr bool every_alternative_comes_back_and_every_cut_is_an_error()
{
    const std::vector<any_item> all{std::uint64_t{24},
                                    std::int64_t{-500},
                                    std::vector<std::byte>{std::byte{1}, std::byte{2}},
                                    std::string{"text"},
                                    std::vector<std::string>{"a", "b"},
                                    size{2, -1},
                                    point{3, -4},
                                    true,
                                    nullptr,
                                    1.5,
                                    cbor::simple_value{std::uint8_t{16}}};
    for (const any_item &written : all) {
        const std::vector<std::byte> bytes = encoded(written);
        any_item read{std::string{"set before the call"}};
        auto r = cbor::structs::decode(bytes, read);
        if (!r || r.offset != bytes.size() || !(read == written))
            return false;
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            any_item cut;
            const auto of_the_cut = cbor::structs::decode(std::span{bytes}.first(kept), cut);
            if (of_the_cut)
                return false;
        }
    }
    return true;
}
static_assert(every_alternative_comes_back_and_every_cut_is_an_error());

}

// The declaration says: the head of the item selects the alternative, and the bytes of the variant are the
// bytes of its alternative alone. Each alternative reads what the plain type wrote.
TEST_CASE("a variant with no tags selects each major type by the head")
{
    const auto check = [](const any_item &expected, const std::vector<std::byte> &bytes) {
        any_item read;
        auto r = cbor::structs::decode(bytes, read);
        REQUIRE(r);
        CHECK(r.offset == bytes.size());
        CHECK(read.index() == expected.index());
        CHECK(read == expected);
        CHECK(encoded(expected) == bytes);
    };
    check(std::uint64_t{0}, encoded(std::uint64_t{0}));
    check(std::int64_t{-1}, encoded(std::int64_t{-1}));
    check(std::vector<std::byte>{std::byte{7}}, encoded(std::vector<std::byte>{std::byte{7}}));
    check(std::string{"a"}, encoded(std::string{"a"}));
    check(std::vector<std::string>{"x"}, encoded(std::vector<std::string>{"x"}));
    check(size{4, 3}, encoded(size{4, 3}));
    check(point{1, 2}, encoded(point{1, 2}));
    check(false, encoded(false));
    check(nullptr, encoded(nullptr));
    check(-2.5, encoded(-2.5));
    check(cbor::simple_value{std::uint8_t{255}}, encoded(cbor::simple_value{std::uint8_t{255}}));
}

// The rule of the owner: major type 0 fills the alternative that holds no negative number, major type 1 the one
// that holds negative numbers. CBOR writes a signed value of 0 or more as major type 0, so it reads back as the
// unsigned alternative; the value stays the same.
TEST_CASE("major type 0 fills the unsigned alternative and major type 1 the signed one")
{
    using number = std::variant<std::int64_t, std::uint64_t>;
    const auto read_of = [](const std::vector<std::byte> &bytes) {
        number read;
        auto r = cbor::structs::decode(bytes, read);
        REQUIRE(r);
        return read;
    };
    CHECK(read_of(encoded(number{std::int64_t{5}})) == number{std::uint64_t{5}});
    CHECK(read_of(encoded(number{std::int64_t{-1}})) == number{std::int64_t{-1}});
    CHECK(read_of(encoded(number{std::numeric_limits<std::int64_t>::min()})) ==
          number{std::numeric_limits<std::int64_t>::min()});
    CHECK(read_of(encoded(number{std::numeric_limits<std::uint64_t>::max()})) ==
          number{std::numeric_limits<std::uint64_t>::max()});
    // With no unsigned alternative, major type 0 fills the signed one where the value fits.
    using only_signed = std::variant<std::int64_t, std::string>;
    only_signed signed_read;
    auto fits = cbor::structs::decode(encoded(std::uint64_t{7}), signed_read);
    REQUIRE(fits);
    CHECK(signed_read == only_signed{std::int64_t{7}});
    auto too_large = cbor::structs::decode(encoded(std::numeric_limits<std::uint64_t>::max()), signed_read);
    CHECK(too_large.ec == cbor::errc::result_out_of_range);
    CHECK(too_large.offset == 0);
}

// The range of an integer belongs to the selection: a value that the unsigned alternative does not hold goes to
// the signed one, and a value that no alternative holds is out of range.
TEST_CASE("an integer alternative takes only the values it holds")
{
    using small = std::variant<std::uint8_t, std::int16_t>;
    small read;
    REQUIRE(cbor::structs::decode(encoded(std::uint64_t{255}), read));
    CHECK(read == small{std::uint8_t{255}});
    REQUIRE(cbor::structs::decode(encoded(std::uint64_t{256}), read));
    CHECK(read == small{std::int16_t{256}});
    REQUIRE(cbor::structs::decode(encoded(std::int64_t{-128}), read));
    CHECK(read == small{std::int16_t{-128}});
    auto above = cbor::structs::decode(encoded(std::uint64_t{40000}), read);
    CHECK(above.ec == cbor::errc::result_out_of_range);
    auto below = cbor::structs::decode(encoded(std::int64_t{-40000}), read);
    CHECK(below.ec == cbor::errc::result_out_of_range);
}

// A head that no alternative takes is an incorrect type at the place of the head; an error inside the selected
// alternative is reported at its own place.
TEST_CASE("a variant with no tags reports the place of the error")
{
    using two = std::variant<std::uint64_t, std::string>;
    two read;
    auto of_a_float = cbor::structs::decode(encoded(1.5), read);
    CHECK(of_a_float.ec == cbor::errc::incorrect_type);
    CHECK(of_a_float.offset == 0);
    const std::vector<std::byte> in_an_array = encoded(std::vector<std::variant<std::uint64_t, double>>{1u, 2.5});
    std::vector<two> elements;
    auto of_the_second = cbor::structs::decode(in_an_array, elements);
    CHECK(of_the_second.ec == cbor::errc::incorrect_type);
    // The second element is the last bytes of the array.
    CHECK(of_the_second.offset == in_an_array.size() - encoded(2.5).size());
    using with_a_list = std::variant<std::uint64_t, std::vector<std::uint64_t>>;
    with_a_list list_read;
    const std::vector<std::byte> list_with_text = encoded(std::vector<std::variant<std::uint64_t, std::string>>{1u, std::string{"x"}});
    auto inside = cbor::structs::decode(list_with_text, list_read);
    CHECK(inside.ec == cbor::errc::incorrect_type);
    CHECK(inside.offset == list_with_text.size() - encoded(std::string{"x"}).size());
}

// The declaration says that the read fills the alternative it selects; where the variant holds it already, the
// text keeps its memory.
TEST_CASE("a variant with no tags fills the alternative that it holds")
{
    using two = std::variant<std::uint64_t, std::string>;
    two read{std::string(64, 'x')};
    const auto *memory = std::get<std::string>(read).data();
    REQUIRE(cbor::structs::decode(encoded(std::string{"short"}), read));
    CHECK(std::get<std::string>(read) == "short");
    CHECK(std::get<std::string>(read).data() == memory);
}

// A tagged alternative selects by its tag beside alternatives that the head selects, and the variant nests as
// every other data item: an element, a member, the value of an optional, and the end of a path.
TEST_CASE("a variant with tags and with no tags nests as every data item")
{
    using mixed = std::variant<point, std::int64_t, std::string>;
    struct holder {
        mixed first;
        std::vector<mixed> others;
        std::optional<mixed> maybe;
        bool operator==(const holder &) const = default;
    };
    const holder written{point{1, 1}, {mixed{std::int64_t{-3}}, mixed{std::string{"s"}}, mixed{point{0, 9}}}, mixed{std::int64_t{-7}}};
    const std::vector<std::byte> bytes = encoded(written);
    holder read;
    REQUIRE(cbor::structs::decode(bytes, read));
    CHECK(read == written);
    mixed second;
    REQUIRE(cbor::structs::at_path<"$.others[1]">(bytes, second));
    CHECK(second == mixed{std::string{"s"}});
}

// A set and an integer of 128 bits did not compile as an alternative while only the tag selected it. The head
// selects them now, beside a time that its tag selects.
TEST_CASE("a set and an integer of 128 bits stand beside a time")
{
    using seconds = std::chrono::sys_seconds;
    using with_a_set = std::variant<seconds, std::set<std::string>>;
    for (const with_a_set &written : {with_a_set{seconds{std::chrono::seconds{1}}}, with_a_set{std::set<std::string>{"a", "b"}}}) {
        with_a_set read;
        REQUIRE(cbor::structs::decode(encoded(written), read));
        CHECK(read == written);
    }
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 wide;
    using with_a_wide_integer = std::variant<seconds, wide>;
    const wide above_64_bits = wide{std::numeric_limits<std::uint64_t>::max()} + 1;
    for (const with_a_wide_integer &written :
         {with_a_wide_integer{seconds{std::chrono::seconds{1}}}, with_a_wide_integer{wide{5}}, with_a_wide_integer{above_64_bits}}) {
        with_a_wide_integer read;
        REQUIRE(cbor::structs::decode(encoded(written), read));
        CHECK(read == written);
    }
#endif
}

// A map takes a variant as its key where every alternative is a key that a map takes.
TEST_CASE("a variant is the key of a map")
{
    using key = std::variant<std::uint64_t, std::string>;
    const std::map<key, std::int64_t> written{{key{std::uint64_t{1}}, 10}, {key{std::string{"a"}}, 20}};
    std::map<key, std::int64_t> read;
    REQUIRE(cbor::structs::decode(encoded(written), read));
    CHECK(read == written);
}

// An alternative that is a std::optional takes null and every head that its value takes. An alternative that
// is a std::variant takes every head that one of its alternatives takes. The head selects them as it selects
// every other alternative.
TEST_CASE("the head selects an alternative that is an optional or a variant")
{
    using with_an_optional = std::variant<std::optional<std::string>, std::uint8_t>;
    with_an_optional maybe{std::uint8_t{3}};
    REQUIRE(cbor::structs::decode(encoded(nullptr), maybe));
    CHECK(maybe == with_an_optional{std::optional<std::string>{}});
    REQUIRE(cbor::structs::decode(encoded(std::string{"a"}), maybe));
    CHECK(maybe == with_an_optional{std::optional<std::string>{"a"}});
    REQUIRE(cbor::structs::decode(encoded(std::uint8_t{7}), maybe));
    CHECK(maybe == with_an_optional{std::uint8_t{7}});

    using nested = std::variant<std::variant<std::string, bool>, std::uint8_t>;
    nested read{std::uint8_t{3}};
    REQUIRE(cbor::structs::decode(encoded(true), read));
    CHECK(read == nested{std::variant<std::string, bool>{true}});
    REQUIRE(cbor::structs::decode(encoded(std::string{"b"}), read));
    CHECK(read == nested{std::variant<std::string, bool>{std::string{"b"}}});
}

// The head of the item selects the alternative, so the head must be whole. Bytes that end inside the head are
// an unexpected end at the end of the bytes. The input is the integer 70000, which has a head of five bytes,
// cut to two bytes.
TEST_CASE("a variant with no tags gives an unexpected end where the bytes end inside the head")
{
    const std::vector<std::byte> whole = encoded(std::uint32_t{70000});
    const std::size_t kept = 2;
    std::variant<std::uint32_t, std::string> read{std::string{"set before the call"}};
    auto r = cbor::structs::decode(std::span{whole}.first(kept), read);
    CHECK(r.ec == cbor::errc::unexpected_end);
    CHECK(r.offset == kept);
    CHECK(read == std::variant<std::uint32_t, std::string>{});
}

// The tag of a cbor::tagged_item selects it. Content of another type behind that tag is an incorrect type at the
// place of the content, behind the tag head.
TEST_CASE("a tagged item of a variant with no tags reports an error of its content at the content")
{
    using tagged_text = cbor::tagged_item<std::string, 3700>;
    const std::vector<std::byte> bytes = encoded(cbor::tagged_item<std::uint8_t, 3700>{5});
    std::variant<tagged_text, std::uint8_t> read{std::uint8_t{3}};
    auto r = cbor::structs::decode(bytes, read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == bytes.size() - encoded(std::uint8_t{5}).size());
    CHECK(read == std::variant<tagged_text, std::uint8_t>{});
}
