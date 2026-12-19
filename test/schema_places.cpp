#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <string_view>
#include <set>
#include <limits>
#include <initializer_list>
#include <chrono>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

// A struct with one member of the shape under test, and a member behind it.
template <class T> struct holds_one {
    T inside;
    std::uint8_t after;
};
template <class Number> struct fixed_element {
    std::uint8_t before;
    Number number;
};
template <class Number> struct dynamic_element {
    std::string text;
    Number number;
};
template <class Number> struct text_and_fixed_struct {
    std::string text;
    fixed_element<Number> element;
};

template <class Number> using vector_of_fixed_structs = std::vector<fixed_element<Number>>;
template <class Number> using vector_of_dynamic_structs = std::vector<dynamic_element<Number>>;
template <class Number> using array_of_dynamic_structs = std::array<dynamic_element<Number>, 2>;
template <class Number> using optional_number = std::optional<Number>;
template <class Number> using optional_dynamic_struct = std::optional<dynamic_element<Number>>;
template <class Number> using variant_with_a_number = std::variant<std::string, Number>;
template <class Number> using map_of_texts_to_numbers = std::map<std::string, Number>;
template <class Number> using map_of_numbers_to_numbers = std::map<std::uint16_t, Number>;
template <class Number> using tagged_number = cbor::tagged_item<Number, 40000>;
template <class Number> using tuple_with_a_number = std::tuple<std::string, Number, std::string>;

// A uint32 and an int32 have the same bytes on the wire for a number that both hold, so the two forms of a
// shape have one layout. This number fits a uint32 and no int32.

}
template <class T> struct cbor::describe_members<holds_one<T>> {
    static constexpr std::uint64_t tag{2001};
};
template <class Number> struct cbor::describe_members<fixed_element<Number>> {
    static constexpr std::uint64_t tag{2002};
};
template <class Number> struct cbor::describe_members<dynamic_element<Number>> {
    static constexpr std::uint64_t tag{2003};
};
template <class Number> struct cbor::describe_members<text_and_fixed_struct<Number>> {
    static constexpr std::uint64_t tag{2004};
};
namespace
{

constexpr std::uint32_t fits_no_int32 = 4000000000U;
// The head of a number is one byte, and the bytes of the number follow it (RFC 8949, section 3).
constexpr std::size_t size_of_the_head_of_a_number = 1;

// The declaration of the checked decode says that a number that the type does not hold is an error at the
// place of that number. The place is not taken from the library: two messages that differ only in the one
// number are compared, and the number starts one head before their first different byte.
template <template <class> class Shape>
void the_number_that_does_not_fit_is_refused_at_its_place(const Shape<std::uint32_t> &with_a_small_number,
                                                          const Shape<std::uint32_t> &with_the_large_number)
{
    std::vector<std::byte> good, wrong;
    cbor::schema::encode(good, holds_one<Shape<std::uint32_t>>{with_a_small_number, 7});
    cbor::schema::encode(wrong, holds_one<Shape<std::uint32_t>>{with_the_large_number, 7});
    REQUIRE(good.size() == wrong.size());
    const auto first_difference = std::ranges::mismatch(good, wrong).in1;
    REQUIRE(first_difference != good.end());
    const std::size_t place_of_the_number =
        static_cast<std::size_t>(std::ranges::distance(good.begin(), first_difference)) - size_of_the_head_of_a_number;

    holds_one<Shape<std::int32_t>> as_signed{};
    auto fits = cbor::schema::decode(good, as_signed);
    CHECK(fits);
    CHECK(fits.offset == good.size());
    CHECK(as_signed.after == 7);

    auto refused = cbor::schema::decode(wrong, as_signed);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::result_out_of_range);
    CHECK(refused.offset == place_of_the_number);
    CHECK(as_signed.after == 0);

    // The unverified mode checks no type and no range, so it reads the same bytes.
    auto unverified = cbor::schema::unverified_decode(wrong, as_signed);
    CHECK(unverified);
    CHECK(unverified.offset == wrong.size());
    CHECK(as_signed.after == 7);
}

}

TEST_CASE("a number that the type does not hold is refused at its place inside each dynamic shape")
{
    SUBCASE("the second struct of a vector of structs of fixed size")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<vector_of_fixed_structs>({{1, 5}, {2, 5}},
                                                                                      {{1, 5}, {2, fits_no_int32}});
    }
    SUBCASE("the second struct of a vector of structs with a text")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<vector_of_dynamic_structs>(
            {{"a", 5}, {"bc", 5}}, {{"a", 5}, {"bc", fits_no_int32}});
    }
    SUBCASE("the second struct of a std::array of structs with a text")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<array_of_dynamic_structs>(
            {{{"a", 5}, {"bc", 5}}}, {{{"a", 5}, {"bc", fits_no_int32}}});
    }
    SUBCASE("an optional number and an optional struct")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<optional_number>(5, fits_no_int32);
        the_number_that_does_not_fit_is_refused_at_its_place<optional_dynamic_struct>(
            dynamic_element<std::uint32_t>{"a", 5}, dynamic_element<std::uint32_t>{"a", fits_no_int32});
    }
    SUBCASE("the alternative of a variant")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<variant_with_a_number>(std::uint32_t{5}, fits_no_int32);
    }
    SUBCASE("the second value of a map with texts and of a map of numbers")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<map_of_texts_to_numbers>(
            {{"a", 5}, {"b", 5}}, {{"a", 5}, {"b", fits_no_int32}});
        the_number_that_does_not_fit_is_refused_at_its_place<map_of_numbers_to_numbers>(
            {{1, 5}, {2, 5}}, {{1, 5}, {2, fits_no_int32}});
    }
    SUBCASE("the content of a tagged item and the element of a tuple")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<tagged_number>({5}, {fits_no_int32});
        the_number_that_does_not_fit_is_refused_at_its_place<tuple_with_a_number>({"a", 5, "b"},
                                                                                  {"a", fits_no_int32, "b"});
    }
    SUBCASE("a struct of fixed size behind a text")
    {
        the_number_that_does_not_fit_is_refused_at_its_place<text_and_fixed_struct>({"a", {1, 5}},
                                                                                    {"a", {1, fits_no_int32}});
    }
}

namespace
{

struct numbers_and_structs {
    std::uint16_t first;
    std::vector<dynamic_element<std::uint32_t>> structs;
    std::vector<std::uint16_t> numbers;
    std::array<std::uint32_t, 3> fixed_numbers;
    std::uint32_t last;
};

}
CBOR_DEFINE_TYPE(numbers_and_structs, 2005);

// The declaration of at_path says that after a success the offset of the result is the place of the member.
// The item at that place is read again by cbor::structs, which reads any CBOR; a number of a typed array has
// no head, so its bytes at that place are compared with the bytes of the number in little endian.
TEST_CASE("the offset of a path read is the place of the member")
{
    const numbers_and_structs value{513, {{"a", 70000}, {"bc", 70001}}, {258, 772, 1286}, {{7, 8, 9}}, 4000000000U};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    const auto the_item_at = [&](std::size_t place, auto &read) {
        return cbor::structs::decode(std::span<const std::byte>{encoded}.subspan(place), read);
    };

    std::uint16_t first = 0, again16 = 0;
    auto a = cbor::schema::at_path<"$.first", numbers_and_structs>(encoded, first);
    REQUIRE(a);
    auto a_again = the_item_at(a.offset, again16);
    CHECK(a_again);
    CHECK(again16 == 513);

    std::uint32_t last = 0, again32 = 0;
    auto b = cbor::schema::unverified_at_path<"$.last", numbers_and_structs>(encoded, last);
    REQUIRE(b);
    auto b_again = the_item_at(b.offset, again32);
    CHECK(b_again);
    CHECK(again32 == 4000000000U);

    std::uint32_t inside = 0;
    auto c = cbor::schema::at_path<"$.structs[{}].number", numbers_and_structs>(encoded, inside, 1);
    REQUIRE(c);
    again32 = 0;
    auto c_again = the_item_at(c.offset, again32);
    CHECK(c_again);
    CHECK(again32 == 70001);

    const auto the_number_in_little_endian_at = [&](std::size_t place) {
        std::array<std::byte, sizeof(std::uint16_t)> bytes{};
        std::ranges::copy(std::span<const std::byte>{encoded}.subspan(place, sizeof(std::uint16_t)), bytes.begin());
        return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[0]) |
                                          (std::to_integer<unsigned>(bytes[1]) << 8U));
    };
    std::uint16_t number = 0;
    auto d = cbor::schema::at_path<"$.numbers[2]", numbers_and_structs>(encoded, number);
    REQUIRE(d);
    CHECK(number == 1286);
    CHECK(the_number_in_little_endian_at(d.offset) == 1286);
    auto e = cbor::schema::at_path<"$.numbers[{}]", numbers_and_structs>(encoded, number, -2);
    REQUIRE(e);
    CHECK(number == 772);
    CHECK(the_number_in_little_endian_at(e.offset) == 772);
    auto f = cbor::schema::unverified_at_path<"$.numbers[{}]", numbers_and_structs>(encoded, number, 0);
    REQUIRE(f);
    CHECK(the_number_in_little_endian_at(f.offset) == 258);

    const auto the_uint32_in_little_endian_at = [&](std::size_t place) {
        std::uint32_t found = 0;
        for (std::size_t i = sizeof(std::uint32_t); i > 0; --i)
            found = (found << 8U) | std::to_integer<std::uint32_t>(encoded[place + i - 1]);
        return found;
    };
    std::uint32_t fixed_number = 0;
    auto g = cbor::schema::at_path<"$.fixed_numbers[{}]", numbers_and_structs>(encoded, fixed_number, 2);
    REQUIRE(g);
    CHECK(fixed_number == 9);
    CHECK(the_uint32_in_little_endian_at(g.offset) == 9);
    auto h = cbor::schema::at_path<"$.fixed_numbers[0]", numbers_and_structs>(encoded, fixed_number);
    REQUIRE(h);
    CHECK(the_uint32_in_little_endian_at(h.offset) == 7);
}

namespace
{

// The first byte in which two messages of one size differ.
std::size_t place_of_the_first_difference(const std::vector<std::byte> &one, const std::vector<std::byte> &other)
{
    REQUIRE(one.size() == other.size());
    const auto found = std::ranges::mismatch(one, other).in1;
    REQUIRE(found != one.end());
    return static_cast<std::size_t>(std::ranges::distance(one.begin(), found));
}

// An offset of a jump table is a number of four bytes behind its head. Two offsets below 256 differ in the last
// of the four bytes, so the entry starts four bytes before the first different byte.
constexpr std::size_t bytes_of_an_entry_before_its_last = 4;

// The declaration of decode says that the members stand in the order of T, in both modes: an element that does
// not start where the element before it ended is refused. The wrong table comes from the encode of a second
// value whose first element is one byte shorter; the test holds no byte and takes no place from the library.
template <class T> void an_element_that_starts_at_another_place_is_refused(const T &value, const T &with_a_shorter_first)
{
    std::vector<std::byte> encoded, shorter;
    cbor::schema::encode(encoded, holds_one<T>{value, 7});
    cbor::schema::encode(shorter, holds_one<T>{with_a_shorter_first, 7});
    REQUIRE(encoded.size() == shorter.size() + 1);
    // The two messages are equal up to the entry of the second element.
    const std::vector<std::byte> start_of_the_longer(encoded.begin(), encoded.begin() + static_cast<std::ptrdiff_t>(shorter.size()));
    const std::size_t difference = place_of_the_first_difference(start_of_the_longer, shorter);
    const std::size_t place_of_the_entry = difference - bytes_of_an_entry_before_its_last;
    std::ranges::copy(std::span{shorter}.subspan(place_of_the_entry, bytes_of_an_entry_before_its_last + 1),
                      std::span{encoded}.subspan(place_of_the_entry).begin());

    holds_one<T> checked{}, unverified{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, unverified);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(second.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == place_of_the_entry);
    CHECK(second.offset == place_of_the_entry);
    CHECK(checked.after == 0);
    CHECK(unverified.after == 0);
}

}

TEST_CASE("an element that does not start where the one before it ended is refused at its entry, in both modes")
{
    SUBCASE("in an array of texts")
    {
        an_element_that_starts_at_another_place_is_refused<std::vector<std::string>>({"xx", "y", "z"}, {"x", "y", "z"});
    }
    SUBCASE("in a map with texts")
    {
        an_element_that_starts_at_another_place_is_refused<std::map<std::string, std::uint16_t>>(
            {{"aa", 1}, {"bbb", 2}, {"cccc", 3}}, {{"a", 1}, {"bbb", 2}, {"cccc", 3}});
    }
    SUBCASE("in a set of texts")
    {
        an_element_that_starts_at_another_place_is_refused<std::set<std::string>>({"aa", "bbb", "cccc"},
                                                                                {"a", "bbb", "cccc"});
    }
}

// The declaration of the checked decode says that it compares each tag. The two numbers 40000 and 40001 differ
// in the last of the two bytes behind the initial byte of the tag, so the tag starts two bytes before the
// first different byte.
TEST_CASE("another tag before a text is refused at the place of the tag")
{
    std::vector<std::byte> encoded, with_another_tag;
    cbor::schema::encode(encoded, holds_one<cbor::tagged_item<std::string, 40000>>{{"a text"}, 7});
    cbor::schema::encode(with_another_tag, holds_one<cbor::tagged_item<std::string, 40001>>{{"a text"}, 7});
    const std::size_t place_of_the_tag = place_of_the_first_difference(encoded, with_another_tag) - 2;
    holds_one<cbor::tagged_item<std::string, 40000>> value{};
    auto r = cbor::schema::decode(with_another_tag, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_tag);
    CHECK(value.after == 0);
}

// Each alternative of a variant comes back at run time, and an index that the type does not have is refused at
// the place of the index: the index is a number of one byte behind its head, so it starts one byte before the
// first byte in which the messages of two alternatives differ.
TEST_CASE("each alternative of a variant comes back, and an index outside is refused at its place")
{
    using three = std::variant<std::string, std::uint32_t, std::uint16_t>;
    using two = std::variant<std::string, std::uint32_t>;
    for (const two &value : {two{std::string{"a text"}}, two{std::uint32_t{70000}}}) {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_one<two>{value, 7});
        holds_one<two> checked{}, unverified{};
        auto a = cbor::schema::decode(encoded, checked);
        auto b = cbor::schema::unverified_decode(encoded, unverified);
        CHECK(a);
        CHECK(b);
        CHECK(checked.inside == value);
        CHECK(unverified.inside == value);
    }
    std::vector<std::byte> of_the_second, of_the_third;
    cbor::schema::encode(of_the_second, holds_one<three>{three{std::in_place_index<1>, 5U}, 7});
    cbor::schema::encode(of_the_third, holds_one<three>{three{std::in_place_index<2>, std::uint16_t{5}}, 7});
    std::vector<std::byte> start_of_the_second(of_the_second.begin(),
                                               of_the_second.begin() + static_cast<std::ptrdiff_t>(of_the_third.size()));
    const std::size_t place_of_the_index = place_of_the_first_difference(start_of_the_second, of_the_third) - 1;
    for (const bool is_checked : {true, false}) {
        holds_one<two> value{{}, 9};
        auto r = is_checked ? cbor::schema::decode(of_the_third, value) : cbor::schema::unverified_decode(of_the_third, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::result_out_of_range);
        CHECK(r.offset == place_of_the_index);
        CHECK(value.after == 0);
    }
}

// A date before 1970 has a negative count of days. It comes back at run time in both modes.
TEST_CASE("a date before 1970 comes back")
{
    const std::chrono::year_month_day day = std::chrono::year{1969} / std::chrono::December / 30;
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_one<std::chrono::year_month_day>{day, 7});
    holds_one<std::chrono::year_month_day> checked{}, unverified{};
    auto a = cbor::schema::decode(encoded, checked);
    auto b = cbor::schema::unverified_decode(encoded, unverified);
    CHECK(a);
    CHECK(b);
    CHECK(checked.inside == day);
    CHECK(unverified.inside == day);
}

// The declaration of at_path says that an index is checked against the count of its array and that a negative
// index counts from the end. The borders: the first and the last element from each side are read, and the
// index one behind each end is path_not_found; for cbor::schema and for the reader of plain CBOR.
TEST_CASE("an index at each border of its array is read, and one behind each border is path_not_found")
{
    const numbers_and_structs value{513, {{"a", 70000}, {"bc", 70001}}, {258, 772, 1286}, {{7, 8, 9}}, 4000000000U};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    for (const auto &[index, expected] : std::initializer_list<std::pair<std::int64_t, std::uint32_t>>{
             {0, 70000}, {1, 70001}, {-1, 70001}, {-2, 70000}}) {
        CAPTURE(index);
        std::uint32_t number = 0, unverified = 0;
        auto a = cbor::schema::at_path<"$.structs[{}].number", numbers_and_structs>(encoded, number, index);
        auto b = cbor::schema::unverified_at_path<"$.structs[{}].number", numbers_and_structs>(encoded, unverified, index);
        CHECK(a);
        CHECK(b);
        CHECK(number == expected);
        CHECK(unverified == expected);
    }
    for (const std::int64_t outside : {std::int64_t{2}, std::int64_t{-3}, std::numeric_limits<std::int64_t>::max(),
                                       std::numeric_limits<std::int64_t>::min()}) {
        CAPTURE(outside);
        std::uint32_t number = 9, unverified = 9;
        auto a = cbor::schema::at_path<"$.structs[{}].number", numbers_and_structs>(encoded, number, outside);
        auto b = cbor::schema::unverified_at_path<"$.structs[{}].number", numbers_and_structs>(encoded, unverified, outside);
        CHECK_FALSE(a);
        CHECK_FALSE(b);
        CHECK(a.ec == cbor::errc::path_not_found);
        CHECK(b.ec == cbor::errc::path_not_found);
        CHECK(number == 0);
        CHECK(unverified == 0);
    }
    // An unsigned index: the count itself is one behind the end.
    std::uint32_t number = 9;
    auto last = cbor::schema::at_path<"$.structs[{}].number", numbers_and_structs>(encoded, number, std::size_t{1});
    CHECK(last);
    CHECK(number == 70001);
    auto behind = cbor::schema::at_path<"$.structs[{}].number", numbers_and_structs>(encoded, number, std::size_t{2});
    CHECK_FALSE(behind);
    CHECK(behind.ec == cbor::errc::path_not_found);

    // The reader of plain CBOR, over an array of texts that cbor::structs wrote.
    std::vector<std::byte> texts;
    cbor::structs::encode(texts, std::vector<std::string>{"first", "second", "third"});
    for (const auto &[index, expected] : std::initializer_list<std::pair<std::int64_t, std::string_view>>{
             {0, "first"}, {2, "third"}, {-1, "third"}, {-3, "first"}}) {
        CAPTURE(index);
        std::string text;
        auto r = cbor::structs::at_path<"$[{}]">(texts, text, index);
        CHECK(r);
        CHECK(text == expected);
    }
    for (const std::int64_t outside : {std::int64_t{3}, std::int64_t{-4}}) {
        CAPTURE(outside);
        std::string text = "kept";
        auto r = cbor::structs::at_path<"$[{}]">(texts, text, outside);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::path_not_found);
        CHECK(text.empty());
    }
    std::string text = "kept";
    auto behind_the_end = cbor::structs::at_path<"$[{}]">(texts, text, std::size_t{3});
    CHECK_FALSE(behind_the_end);
    CHECK(behind_the_end.ec == cbor::errc::path_not_found);
}

namespace
{

struct two_texts_and_a_number {
    std::uint8_t before;
    std::string first;
    std::string second;
};

}
CBOR_DEFINE_TYPE(two_texts_and_a_number, 2006);

// The entry of a member in the jump table is a number of four bytes, and the checked mode compares its head.
// The entry of the second text is found as before: two messages whose first text differs by one byte differ
// first in the last byte of that entry. Its head then gets the first byte of the message, which is the head
// of a tag and no head of a number.
TEST_CASE("an entry of the jump table with another head is refused at the entry by the checked mode")
{
    std::vector<std::byte> encoded, shorter;
    cbor::schema::encode(encoded, two_texts_and_a_number{7, "xx", "y"});
    cbor::schema::encode(shorter, two_texts_and_a_number{7, "x", "y"});
    const std::vector<std::byte> start(encoded.begin(), encoded.begin() + static_cast<std::ptrdiff_t>(shorter.size()));
    const std::size_t place_of_the_entry = place_of_the_first_difference(start, shorter) - bytes_of_an_entry_before_its_last;
    encoded[place_of_the_entry] = encoded.front();

    two_texts_and_a_number checked{};
    auto whole = cbor::schema::decode(encoded, checked);
    CHECK_FALSE(whole);
    CHECK(whole.ec == cbor::errc::incorrect_type);
    CHECK(whole.offset == place_of_the_entry);

    std::string text = "kept";
    auto by_path = cbor::schema::at_path<"$.second", two_texts_and_a_number>(encoded, text);
    CHECK_FALSE(by_path);
    CHECK(by_path.ec == cbor::errc::incorrect_type);
    CHECK(by_path.offset == place_of_the_entry);
    CHECK(text.empty());

    // The unverified mode reads the offset behind the head and does not compare the head.
    auto unverified = cbor::schema::unverified_at_path<"$.second", two_texts_and_a_number>(encoded, text);
    CHECK(unverified);
    CHECK(text == "y");
}

// The same for the entry of an element in the table of an array of texts, read through a path.
TEST_CASE("an entry of the table of an array with another head is refused at the entry by the checked mode")
{
    using texts = holds_one<std::vector<std::string>>;
    std::vector<std::byte> encoded, shorter;
    cbor::schema::encode(encoded, texts{{"xx", "y", "z"}, 7});
    cbor::schema::encode(shorter, texts{{"x", "y", "z"}, 7});
    const std::vector<std::byte> start(encoded.begin(), encoded.begin() + static_cast<std::ptrdiff_t>(shorter.size()));
    const std::size_t place_of_the_entry = place_of_the_first_difference(start, shorter) - bytes_of_an_entry_before_its_last;
    encoded[place_of_the_entry] = encoded.front();

    std::string text = "kept";
    auto by_path = cbor::schema::at_path<"$.inside[1]", texts>(encoded, text);
    CHECK_FALSE(by_path);
    CHECK(by_path.ec == cbor::errc::incorrect_type);
    CHECK(by_path.offset == place_of_the_entry);
    CHECK(text.empty());
    auto unverified = cbor::schema::unverified_at_path<"$.inside[1]", texts>(encoded, text);
    CHECK(unverified);
    CHECK(text == "y");
}

namespace
{

// A container of dynamic elements holds its count twice: before its table and before its elements. The second
// count is a number of four bytes behind its head, and it stands directly before the first element. The
// place of the first element comes from the reader of plain CBOR, which finds it by its position.
template <class T> void two_counts_that_differ_are_refused_at_the_second(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_one<T>{value, 7});
    // For the plain reader the struct is an array: the fixed member, the entry of the table, and the pair of
    // the container; the second item of that pair holds the elements.
    std::string first_text;
    auto found = cbor::structs::at_path<"$[2][1][0]">(encoded, first_text);
    REQUIRE(found);
    const std::size_t size_of_a_count_with_its_head = 5;
    const std::size_t place_of_the_second_count = found.offset - size_of_a_count_with_its_head;
    // The last byte of the count gets the first byte of the message, which is no count of this value.
    encoded[found.offset - 1] = encoded.front();

    holds_one<T> checked{}, unverified{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, unverified);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == place_of_the_second_count);
    CHECK(checked.after == 0);
    // The unverified mode reads the first count and no second one.
    CHECK(second);
    CHECK(unverified.inside == value);
}

}

TEST_CASE("two counts of a container that differ are refused at the second count by the checked mode")
{
    SUBCASE("an array of texts") { two_counts_that_differ_are_refused_at_the_second<std::vector<std::string>>({"a", "bc"}); }
    SUBCASE("a set of texts") { two_counts_that_differ_are_refused_at_the_second<std::set<std::string>>({"a", "bc"}); }
}

namespace
{

// A std::array that stands in an optional is a member of dynamic size, so its bytes lie behind the fixed part
// of the struct, and a cut can end inside them.
struct arrays_behind_optionals {
    std::optional<std::array<std::uint32_t, 3>> fixed_numbers;
    std::optional<std::array<fixed_element<std::uint16_t>, 2>> corners;
    std::vector<std::uint16_t> numbers;
};

}
CBOR_DEFINE_TYPE(arrays_behind_optionals, 2007);
namespace
{

const arrays_behind_optionals some_arrays_behind_optionals{{{7, 8, 9}}, {{{{1, 10}, {2, 20}}}}, {258, 772, 1286}};

// The places of the three members, from the paths that read them.
struct places_of_the_members {
    std::size_t fixed_numbers;
    std::size_t corners;
    std::size_t numbers;
};
places_of_the_members places_in(const std::vector<std::byte> &encoded)
{
    std::optional<std::array<std::uint32_t, 3>> fixed_numbers;
    std::optional<std::array<fixed_element<std::uint16_t>, 2>> corners;
    std::vector<std::uint16_t> numbers;
    auto a = cbor::schema::at_path<"$.fixed_numbers", arrays_behind_optionals>(encoded, fixed_numbers);
    auto b = cbor::schema::at_path<"$.corners", arrays_behind_optionals>(encoded, corners);
    auto c = cbor::schema::at_path<"$.numbers", arrays_behind_optionals>(encoded, numbers);
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(c);
    return {a.offset, b.offset, c.offset};
}

}

// The bytes as they are: each path reads its element. The tests below change these bytes.
TEST_CASE("a path reads an element of a std::array behind an optional and of a typed vector")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, some_arrays_behind_optionals);
    std::uint32_t fixed_number = 0;
    std::uint16_t number_of_a_corner = 0, number = 0;
    CHECK(cbor::schema::at_path<"$.fixed_numbers[1]", arrays_behind_optionals>(encoded, fixed_number));
    CHECK(cbor::schema::at_path<"$.corners[1].number", arrays_behind_optionals>(encoded, number_of_a_corner));
    CHECK(cbor::schema::at_path<"$.numbers[2]", arrays_behind_optionals>(encoded, number));
    CHECK(fixed_number == 8);
    CHECK(number_of_a_corner == 20);
    CHECK(number == 1286);
}

// The declaration of at_path says that each place lies inside the bytes, in both modes. Bytes that end at the
// first byte of an optional on the way, or one byte inside a std::array of numbers, a std::array of structs
// or a typed vector on the way, end each path with unexpected_end at the end of the bytes.
TEST_CASE("a path whose bytes end inside an optional or a container on the way gives unexpected_end")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, some_arrays_behind_optionals);
    const places_of_the_members places = places_in(encoded);
    const std::span<const std::byte> all{encoded};
    for (const std::size_t kept : {places.fixed_numbers, places.fixed_numbers + 1}) {
        CAPTURE(kept);
        std::uint32_t fixed_number = 5;
        auto checked = cbor::schema::at_path<"$.fixed_numbers[1]", arrays_behind_optionals>(all.first(kept), fixed_number);
        auto unverified = cbor::schema::unverified_at_path<"$.fixed_numbers[1]", arrays_behind_optionals>(all.first(kept), fixed_number);
        CHECK(checked.ec == cbor::errc::unexpected_end);
        CHECK(unverified.ec == cbor::errc::unexpected_end);
        CHECK(checked.offset == kept);
        CHECK(fixed_number == 0);
    }
    for (const std::size_t kept : {places.corners, places.corners + 1}) {
        CAPTURE(kept);
        std::uint16_t number_of_a_corner = 5;
        auto checked = cbor::schema::at_path<"$.corners[1].number", arrays_behind_optionals>(all.first(kept), number_of_a_corner);
        auto unverified =
            cbor::schema::unverified_at_path<"$.corners[1].number", arrays_behind_optionals>(all.first(kept), number_of_a_corner);
        CHECK(checked.ec == cbor::errc::unexpected_end);
        CHECK(unverified.ec == cbor::errc::unexpected_end);
        CHECK(checked.offset == kept);
        CHECK(number_of_a_corner == 0);
    }
    std::uint16_t number = 5;
    auto checked = cbor::schema::at_path<"$.numbers[2]", arrays_behind_optionals>(all.first(places.numbers + 1), number);
    auto unverified = cbor::schema::unverified_at_path<"$.numbers[2]", arrays_behind_optionals>(all.first(places.numbers + 1), number);
    CHECK(checked.ec == cbor::errc::unexpected_end);
    CHECK(unverified.ec == cbor::errc::unexpected_end);
    CHECK(checked.offset == places.numbers + 1);
    CHECK(number == 0);
}

// The declaration of at_path says that it checks the type of each item that it reads. The first head of a
// std::array of numbers, of a std::array of structs and of a typed vector gets the first byte of an encoded
// true, and the checked path refuses it at the place of that container.
TEST_CASE("a container on the way with another first head is refused by the checked path at its place")
{
    std::vector<std::byte> of_true;
    cbor::structs::encode(of_true, true);
    std::vector<std::byte> good;
    cbor::schema::encode(good, some_arrays_behind_optionals);
    const places_of_the_members places = places_in(good);

    std::vector<std::byte> encoded = good;
    encoded[places.fixed_numbers] = of_true.front();
    std::uint32_t fixed_number = 5;
    auto a = cbor::schema::at_path<"$.fixed_numbers[1]", arrays_behind_optionals>(encoded, fixed_number);
    CHECK(a.ec == cbor::errc::incorrect_type);
    CHECK(a.offset == places.fixed_numbers);
    CHECK(fixed_number == 0);

    encoded = good;
    encoded[places.corners] = of_true.front();
    std::uint16_t number_of_a_corner = 5;
    auto b = cbor::schema::at_path<"$.corners[1].number", arrays_behind_optionals>(encoded, number_of_a_corner);
    CHECK(b.ec == cbor::errc::incorrect_type);
    CHECK(b.offset == places.corners);
    CHECK(number_of_a_corner == 0);

    encoded = good;
    encoded[places.numbers] = of_true.front();
    std::uint16_t number = 5;
    auto c = cbor::schema::at_path<"$.numbers[2]", arrays_behind_optionals>(encoded, number);
    CHECK(c.ec == cbor::errc::incorrect_type);
    CHECK(c.offset == places.numbers);
    CHECK(number == 0);
}

