#include "schema_types.hpp"

#include <doctest/doctest.h>

// A std::pair and a std::tuple are an array of their elements in the order of the declaration. The compiler
// runs the round trip and every cut; it has a limit of steps, so the value is small.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_a_tuple_of_three{{7, "a", 200}}));

static_assert(a_path_reads_an_element_of_a_tuple());

TEST_CASE("a pair and a tuple come back, and every cut of their bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(some_tuples()));
}

// The declaration of the checked mode says that it compares each head. A pair of two is no tuple of three.
TEST_CASE("a pair where a tuple of three stands is refused by the checked mode")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_pair{{7, "ab"}});
    holds_a_tuple_of_three value{{9, "kept", 9}};
    auto r = cbor::schema::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(value == holds_a_tuple_of_three{});
}

// A path into a std::tuple passes the elements before its index and reads none of their content. The last
// element stands behind an element of each kind of dynamic size: an array of texts, a full and an empty
// optional, a variant, a map with texts, a struct with texts, an array of arrays, a std::array of texts, a
// tuple with a text, a tagged item with a text and a variant that its tags select. The full value holds the
// alternative of that variant with a text, and the empty value holds the alternative of fixed size. A
// std::map is no constant expression at C++23, so this runs as a test.
TEST_CASE("a path into a tuple passes an element of each kind of dynamic size")
{
    std::vector<std::byte> encoded, with_empty_containers;
    cbor::schema::encode(encoded,
                         holds_a_tuple_with_every_kind{{{"a", "bc"}, "full", {}, std::string{"chosen"}, {{"k", 1}, {"l", 2}},
                                                        {"x", "yz"}, {{1, 2}, {}, {3}}, {"p", "q"}, {"inner", 5}, {"tagged"},
                                                        tagged_with_a_text{"chosen by its tag", 3}, 4660},
                                                       9});
    cbor::schema::encode(with_empty_containers,
                         holds_a_tuple_with_every_kind{{{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, 22136}, 9});
    std::uint16_t last = 0, last_trusted = 0, last_behind_empty = 0;
    auto r1 = cbor::schema::at_path<"$.all[11]", holds_a_tuple_with_every_kind>(encoded, last);
    auto r2 = cbor::schema::unverified_at_path<"$.all[-1]", holds_a_tuple_with_every_kind>(encoded, last_trusted);
    auto r3 = cbor::schema::at_path<"$.all[11]", holds_a_tuple_with_every_kind>(with_empty_containers, last_behind_empty);
    CHECK(r1);
    CHECK(r2);
    CHECK(r3);
    CHECK(last == 4660);
    CHECK(last_trusted == 4660);
    CHECK(last_behind_empty == 22136);

    // Every cut of the bytes before the last element must end the read with no read outside of them.
    for (std::size_t kept = 0; kept + 4 < encoded.size(); ++kept) {
        std::uint16_t cut = 7;
        auto r = cbor::schema::at_path<"$.all[11]", holds_a_tuple_with_every_kind>(std::span{encoded}.first(kept), cut);
        CHECK_FALSE(r);
        CHECK(cut == 0);
    }
}

namespace
{

holds_a_tuple_with_every_kind a_tuple_with_every_kind()
{
    return {{{"a"}, "full", {}, std::string{"chosen"}, {{"k", 1}}, {"x", "yz"}, {{1}}, {"p", "q"}, {"inner", 5}, {"tagged"},
             tagged_point{1, 2}, 4660},
            9};
}

// The place of element 3 of the tuple, the variant of a number and a text.
std::size_t place_of_the_variant_in(const std::vector<std::byte> &encoded)
{
    std::variant<std::uint8_t, std::string> variant;
    auto r = cbor::schema::at_path<"$.all[3]", holds_a_tuple_with_every_kind>(encoded, variant);
    REQUIRE(r);
    return r.offset;
}

}

// A path passes a variant of a number and a text by the index in its heads. An index that names no
// alternative gives no end of the variant, so the path cannot read the element behind it. Today the path
// gives unexpected_end for this. The heads are an array of two and a uint8 of two bytes (RFC 8949, section
// 3), so the argument of the index is the third byte. The new index is the last byte of an encoded uint8.
TEST_CASE("a path does not pass a variant whose index names no alternative")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_tuple_with_every_kind());
    std::vector<std::byte> of_a_nine;
    cbor::schema::encode(of_a_nine, holds_a_uint8{9});
    constexpr std::size_t place_of_the_index = 2;
    encoded[place_of_the_variant_in(encoded) + place_of_the_index] = of_a_nine.back();
    for (const bool is_verified : {true, false}) {
        CAPTURE(is_verified);
        std::uint16_t last = 7;
        auto r = is_verified ? cbor::schema::at_path<"$.all[11]", holds_a_tuple_with_every_kind>(encoded, last)
                             : cbor::schema::unverified_at_path<"$.all[11]", holds_a_tuple_with_every_kind>(encoded, last);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == encoded.size());
        CHECK(last == 0);
    }
}

// The declaration of at_path says that it checks the type of each item that it reads. The head of a tuple
// states its count of elements. The tuple gets the head of a tuple of one element, and the checked path
// refuses it at the place of the tuple.
TEST_CASE("a tuple on the way with the head of another count is refused by the checked path")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_tuple_with_every_kind());
    decltype(holds_a_tuple_with_every_kind::all) tuple;
    auto of_the_tuple = cbor::schema::at_path<"$.all", holds_a_tuple_with_every_kind>(encoded, tuple);
    REQUIRE(of_the_tuple);
    std::vector<std::byte> of_one_element;
    cbor::structs::encode(of_one_element, std::tuple<std::uint8_t>{1});
    encoded[of_the_tuple.offset] = of_one_element.front();
    std::uint16_t last = 7;
    auto r = cbor::schema::at_path<"$.all[11]", holds_a_tuple_with_every_kind>(encoded, last);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == of_the_tuple.offset);
    CHECK(last == 0);
}

// The declaration of decode says that it checks each length. A tagged item with a text starts with its tag
// head. Bytes that end one byte behind the start of that head end inside the head, in both modes.
TEST_CASE("a cut inside the tag head of a tagged item with a text is the end of the bytes in both modes")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_tagged_items{{70000}, {"t"}, 6});
    cbor::tagged_item<std::string, 4294967296> text;
    auto of_the_text = cbor::schema::at_path<"$.text", holds_tagged_items>(encoded, text);
    REQUIRE(of_the_text);
    const std::span<const std::byte> cut = std::span{encoded}.first(of_the_text.offset + 1);
    holds_tagged_items checked{{1}, {"kept"}, 1}, unverified{{1}, {"kept"}, 1};
    auto first = cbor::schema::decode(cut, checked);
    auto second = cbor::schema::unverified_decode(cut, unverified);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::unexpected_end);
    CHECK(second.ec == cbor::errc::unexpected_end);
    CHECK(first.offset == cut.size());
    CHECK(checked == holds_tagged_items{});
    CHECK(unverified == holds_tagged_items{});
}

// A struct with a tag, a tagged item, a time and a date come back, and every cut fails, in both modes. The
// compiler proves small values; it has a limit of steps.
#if !defined(__clang__)
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_tagged_structs{{-1, 2}, {"n", 3}, {{4, -5}}, 6}));
#endif
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_tagged_items{{70000}, {"t"}, 6}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_a_time_and_a_date{seconds_since_the_epoch(-1), a_date(1969, 12, 31), 6}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_a_time_and_a_date{seconds_since_the_epoch(std::numeric_limits<std::int64_t>::max()), a_date(1970, 1, 1), 6}));

static_assert(!is_taken_as_a_tag<0> && !is_taken_as_a_tag<1> && !is_taken_as_a_tag<2> && !is_taken_as_a_tag<3>);
static_assert(!is_taken_as_a_tag<24> && !is_taken_as_a_tag<28> && !is_taken_as_a_tag<29>);
static_assert(!is_taken_as_a_tag<64> && !is_taken_as_a_tag<76> && !is_taken_as_a_tag<87>);
static_assert(!is_taken_as_a_tag<100> && !is_taken_as_a_tag<258> && !is_taken_as_a_tag<1001> && !is_taken_as_a_tag<1002>);
static_assert(!is_taken_as_a_tag<1004> && !is_taken_as_a_tag<21334> && !is_taken_as_a_tag<55799>);
static_assert(!is_taken_as_a_tag<65535> && !is_taken_as_a_tag<4294967295> && !is_taken_as_a_tag<18446744073709551615U>);
static_assert(is_taken_as_a_tag<63> && is_taken_as_a_tag<88> && is_taken_as_a_tag<1703> && is_taken_as_a_tag<65536>);

static_assert(a_path_reads_a_member_of_a_tagged_struct());

// The least and the greatest date that the type holds, and the days around the epoch of RFC 8943.
TEST_CASE("the first and the last date of the calendar come back")
{
    for (const std::chrono::year_month_day day :
         {std::chrono::year::min() / std::chrono::January / 1, std::chrono::year::max() / std::chrono::December / 31,
          a_date(1970, 1, 1), a_date(1969, 12, 31), a_date(2024, 2, 29)}) {
        CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
            holds_a_time_and_a_date{seconds_since_the_epoch(std::numeric_limits<std::int64_t>::min()), day, 1}));
    }
}

// The declaration of the checked mode says that it compares each head, and a tag head is one. The trusted
// mode passes the bytes of the tag head and reads the content.
TEST_CASE("another tag is refused by the checked mode and passed by the trusted mode")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_tagged_items{{70000}, {"text"}, 6});
    holds_another_tagged_item checked{{9}, {"kept"}, 9}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == size_of_the_tag_head + 1);
    CHECK(checked == holds_another_tagged_item{});
    CHECK(second);
    CHECK(trusted == holds_another_tagged_item{{70000}, {"text"}, 6});
}

// A count of days comes from the peer. This message holds a count that no date of the type has; it comes from
// the encode of an int32, whose item replaces the item of the date.
TEST_CASE("a count of days outside of the calendar is refused by the checked mode, and the trusted mode gives a date")
{
    // The first and the last date that the type holds, as counts of days (the calendar of the C++ standard).
    const std::chrono::year_month_day first_date = std::chrono::year::min() / std::chrono::January / 1;
    const std::chrono::year_month_day last_date = std::chrono::year::max() / std::chrono::December / 31;
    const auto days_of = [](std::chrono::year_month_day date) {
        return static_cast<std::int32_t>(std::chrono::sys_days{date}.time_since_epoch().count());
    };
    struct outside {
        std::int32_t days;
        std::chrono::year_month_day nearest;
    };
    // The least int32, and the one day before the first date and after the last one.
    for (const outside &one : {outside{std::numeric_limits<std::int32_t>::min(), first_date},
                               outside{days_of(first_date) - 1, first_date}, outside{days_of(last_date) + 1, last_date}}) {
        CAPTURE(one.days);
        std::vector<std::byte> encoded, number;
        cbor::schema::encode(encoded, holds_a_date{a_date(2000, 1, 1)});
        cbor::schema::encode(number, holds_an_int32{{one.days}});
        // The head of the struct; the tag of a date has two bytes and the tag 1705 has three; an int32 has five.
        const std::size_t place_of_the_days = size_of_the_tag_head + 1 + 2;
        const std::size_t place_of_the_number = size_of_the_tag_head + 1 + 3;
        const std::size_t size_of_an_int32 = 5;
        std::ranges::copy(std::span{number}.subspan(place_of_the_number, size_of_an_int32),
                          std::span{encoded}.subspan(place_of_the_days).begin());
        holds_a_date checked{a_date(1999, 9, 9)}, trusted{};
        auto first = cbor::schema::decode(encoded, checked);
        auto second = cbor::schema::unverified_decode(encoded, trusted);
        CHECK_FALSE(first);
        CHECK(first.ec == cbor::errc::result_out_of_range);
        CHECK(first.offset == place_of_the_days);
        CHECK(second);
        CHECK(trusted.day.ok());
        CHECK(trusted.day == one.nearest);
    }
}

// The declaration of encode says that a date that is no date of the calendar throws std::invalid_argument, and
// that a std::vector then holds what it held before.
TEST_CASE("a write of a date that the calendar does not have throws")
{
    const std::chrono::year_month_day the_30th_of_february = a_date(2023, 2, 30);
    std::vector<std::byte> fixed{std::byte{1}}, dynamic{std::byte{1}};
    CHECK_THROWS_AS(cbor::schema::encode(fixed, holds_a_date{the_30th_of_february}), std::invalid_argument);
    CHECK_THROWS_AS(cbor::schema::encode(dynamic, holds_a_date_and_a_text{"text", the_30th_of_february}),
                    std::invalid_argument);
    CHECK(fixed.size() == 1);
    CHECK(dynamic.size() == 1);
}

static_assert(an_index_of_the_run_time_reads_each_element());

// The declaration says that a count of indices that is not the count of pairs of braces does not compile, and
// an index is an integer: no bool, no character and no floating-point number.
static_assert(takes_one_index<holds_containers_for_an_index, std::size_t> &&
              takes_one_index<holds_containers_for_an_index, std::int8_t>);
static_assert(!takes_no_index<holds_containers_for_an_index> && !takes_two_indices<holds_containers_for_an_index>);
static_assert(!takes_one_index<holds_containers_for_an_index, bool> &&
              !takes_one_index<holds_containers_for_an_index, char> &&
              !takes_one_index<holds_containers_for_an_index, double>);

// An index of the caller meets a count of the message. The first index outside, from the start and from the
// end, the least and the greatest integer and an index into an empty container name no element.
TEST_CASE("an index of the run time outside of its container is path_not_found in both modes")
{
    std::vector<std::byte> encoded, empty;
    cbor::schema::encode(encoded, some_containers());
    cbor::schema::encode(empty, holds_containers_for_an_index{});
    using root = holds_containers_for_an_index;
    CHECK(an_index_of_the_run_time_reads_each_element());
    for (const std::int64_t outside : {std::int64_t{4}, std::int64_t{-5}, std::numeric_limits<std::int64_t>::min(),
                                       std::numeric_limits<std::int64_t>::max()}) {
        CAPTURE(outside);
        std::uint16_t number = 7;
        std::int32_t of_the_array = 7;
        auto r1 = cbor::schema::at_path<"$.numbers[{}]", root>(encoded, number, outside);
        auto r2 = cbor::schema::unverified_at_path<"$.numbers[{}]", root>(encoded, number, outside);
        auto r3 = cbor::schema::at_path<"$.three[{}]", root>(encoded, of_the_array, outside);
        CHECK_FALSE(r1);
        CHECK_FALSE(r2);
        CHECK_FALSE(r3);
        CHECK(r1.ec == cbor::errc::path_not_found);
        CHECK(r2.ec == cbor::errc::path_not_found);
        CHECK(r3.ec == cbor::errc::path_not_found);
        CHECK(number == 0);
        CHECK(of_the_array == 0);
    }
    std::uint32_t cc = 7;
    auto greatest = cbor::schema::at_path<"$.cars[{}].motor.cc", root>(encoded, cc, std::numeric_limits<std::uint64_t>::max());
    CHECK_FALSE(greatest);
    CHECK(greatest.ec == cbor::errc::path_not_found);
    for (const int index : {0, -1}) {
        auto of_nothing = cbor::schema::at_path<"$.cars[{}].motor.cc", root>(empty, cc, index);
        CHECK_FALSE(of_nothing);
        CHECK(of_nothing.ec == cbor::errc::path_not_found);
    }
    // The last and the first element, counted from the end.
    std::uint16_t number = 0;
    auto last = cbor::schema::at_path<"$.numbers[{}]", root>(encoded, number, -1);
    CHECK(last);
    CHECK(number == 40);
    auto first = cbor::schema::at_path<"$.numbers[{}]", root>(encoded, number, -4);
    CHECK(first);
    CHECK(number == 10);
}

// A set of the standard library is no constant expression at C++23, so the sets run as a test: a set of
// numbers, a set of texts, a hashed set and sets in an array, each full and each empty.
TEST_CASE("each kind of set comes back, and every cut of its bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_sets{{1, 2, 65535}, {"a", "", "longer text"}, {-1, 0, 70000}, {{1, 2}, {}, {3}}, 9}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_sets{}));
}

// The specification of sets says that a set with an element twice is not valid. The second element of each
// message gets the bytes of the first, so the test holds no byte.
TEST_CASE("an element that a set already holds is refused in both modes")
{
    SUBCASE("in a set of numbers")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_set_of_numbers{{1, 2}});
        // The head of the struct, its entry, the tag of a set and the head of the array; a number has three bytes.
        const std::size_t size_of_the_tag = 3;
        const std::size_t place_of_the_elements = size_of_the_tag_head + 1 + size_of_a_count + size_of_the_tag + size_of_a_count;
        const std::size_t size_of_an_element = 3;
        std::ranges::copy(std::span{encoded}.subspan(place_of_the_elements, size_of_an_element),
                          std::span{encoded}.subspan(place_of_the_elements + size_of_an_element).begin());
        holds_a_set_of_numbers checked{{9}}, unverified{{9}};
        auto first = cbor::schema::decode(encoded, checked);
        auto second = cbor::schema::unverified_decode(encoded, unverified);
        CHECK_FALSE(first);
        CHECK_FALSE(second);
        CHECK(first.ec == cbor::errc::duplicate_key);
        CHECK(second.ec == cbor::errc::duplicate_key);
        CHECK(first.offset == place_of_the_elements + size_of_an_element);
        CHECK(checked.numbers.empty());
        CHECK(unverified.numbers.empty());
    }
    SUBCASE("in a set of texts")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_set_of_texts{{"a", "b"}});
        // The head of the struct, its entry, the head of the pair, a count, two entries, the tag of a set and
        // a count; a text of one byte has six bytes.
        const std::size_t size_of_the_tag = 3;
        const std::size_t place_of_the_elements =
            size_of_the_tag_head + 1 + size_of_a_count + 1 + size_of_a_count + 2 * size_of_a_count + size_of_the_tag + size_of_a_count;
        const std::size_t size_of_an_element = size_of_a_count + 1;
        std::ranges::copy(std::span{encoded}.subspan(place_of_the_elements, size_of_an_element),
                          std::span{encoded}.subspan(place_of_the_elements + size_of_an_element).begin());
        holds_a_set_of_texts checked{{"kept"}}, unverified{{"kept"}};
        auto first = cbor::schema::decode(encoded, checked);
        auto second = cbor::schema::unverified_decode(encoded, unverified);
        CHECK_FALSE(first);
        CHECK_FALSE(second);
        CHECK(first.ec == cbor::errc::duplicate_key);
        CHECK(second.ec == cbor::errc::duplicate_key);
        CHECK(first.offset == place_of_the_elements + size_of_an_element);
        CHECK(checked.texts.empty());
        CHECK(unverified.texts.empty());
    }
}

// The declaration of the checked mode says that it compares each head, and the tag of a set is one. An array
// of items with no tag is no set.
TEST_CASE("an array with no tag of a set is refused by the checked mode")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_an_array_of_items{{color::red, color::green}});
    holds_a_set_of_colors value{{color::green}};
    auto r = cbor::schema::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(value.numbers.empty());
}

// The declaration of the checked mode says that it compares each head. An element of a set of uint16 gets the
// head of a negative number of two bytes, and the checked mode refuses it at the place of the element.
TEST_CASE("an element of another type in a set of numbers is refused by the checked mode at its place")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_set_of_numbers{{1, 2}});
    // The head of the struct, its entry, the tag of a set and the head of the array.
    const std::size_t size_of_the_tag = 3;
    const std::size_t place_of_the_elements = size_of_the_tag_head + 1 + size_of_a_count + size_of_the_tag + size_of_a_count;
    std::vector<std::byte> of_a_negative_number;
    cbor::structs::encode(of_a_negative_number, std::int16_t{-1000});
    encoded[place_of_the_elements] = of_a_negative_number.front();
    holds_a_set_of_numbers value{{9}};
    auto r = cbor::schema::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_elements);
    CHECK(value.numbers.empty());
}

#if defined(__STDCPP_FLOAT16_T__)
// A std::float16_t is a half-precision number of CBOR: three bytes as a member, two bytes as an element of a
// typed array.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_half_precision{1.5F16, {-0.25F16, 65504.0F16}, {0.0F16, -65504.0F16}, 9}));

// A NaN of half precision keeps its sign and its payload, because the read and the write take its bits.
TEST_CASE("a half-precision number comes back with its bits")
{
    const std::uint16_t nan_with_a_payload = 0xfe05;
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_half_precision{std::bit_cast<std::float16_t>(nan_with_a_payload), {}, {}, 1});
    holds_half_precision back{};
    auto r = cbor::schema::decode(encoded, back);
    REQUIRE(r);
    CHECK(std::bit_cast<std::uint16_t>(back.one) == nan_with_a_payload);
    // The head of the struct, then a half-precision number of three bytes, two as a typed array (a tag of two
    // bytes, a head of one byte and four bytes), a uint8 of two bytes, the entry and an empty typed array.
    CHECK(encoded.size() == size_of_the_tag_head + 1 + 3 + (2 + 1 + 4) + 2 + size_of_a_count + (2 + size_of_a_count));
    std::float16_t second{};
    auto by_path = cbor::schema::at_path<"$.two[{}]", holds_half_precision>(encoded, second, 1);
    CHECK(by_path);
    CHECK(second == 0.0F16);
}
#endif
