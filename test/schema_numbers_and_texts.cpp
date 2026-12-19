#include "schema_types.hpp"

#include <doctest/doctest.h>

static_assert(a_struct_comes_back_and_every_cut_fails_in_both_modes());

static_assert(the_bounds_of_the_type_come_back<std::uint8_t>() && the_bounds_of_the_type_come_back<std::int8_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint16_t>() && the_bounds_of_the_type_come_back<std::int16_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint32_t>() && the_bounds_of_the_type_come_back<std::int32_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint64_t>() && the_bounds_of_the_type_come_back<std::int64_t>());
static_assert(the_value_comes_back(true) && the_value_comes_back(false));
static_assert(the_value_comes_back(-0.0) && the_value_comes_back(std::numeric_limits<double>::infinity()) &&
              the_value_comes_back(-std::numeric_limits<float>::infinity()));

TEST_CASE("a struct with no member, with 23 and with 24 members comes back")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, nothing{});
    CHECK(encoded.size() == size_of_the_tag_head + 1);
    nothing none{};
    auto empty = cbor::schema::decode(encoded, none);
    CHECK(empty);

    around_the_border value{};
    value.before.m23 = 23;
    value.after.m01 = 1;
    value.after.last = true;
    value.end = -2;
    encoded.clear();
    cbor::schema::encode(encoded, value);
    // The outer head, 23 members of two bytes with a head of one byte, 23 of two bytes and a bool with a head of
    // two bytes, and an int16.
    CHECK(encoded.size() == 3 * size_of_the_tag_head + 1 + (1 + 23 * 2) + (2 + 23 * 2 + 1) + 3);
    around_the_border back{};
    auto r = cbor::schema::decode(encoded, back);
    CHECK(r);
    CHECK(back == value);
}

// The declaration says what each mode does with a member of another type and with a number that the type does
// not hold. The wrong bytes come from the encode of a second struct of the same size, so the test holds no byte.
TEST_CASE("the checked mode refuses a wrong type and a number that does not fit, and the trusted mode gives a value")
{
    SUBCASE("a float where a uint32 stands")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_float{1.5F, 7});
        holds_a_uint32 value{9, 9};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::incorrect_type);
        // The head of the array is one byte, so the member stands at the second byte.
        CHECK(checked.offset == size_of_the_tag_head + 1);
        CHECK(value.value == 0);
        CHECK(value.after == 0);
        auto trusted = cbor::schema::unverified_decode(encoded, value);
        CHECK(trusted);
        CHECK(value.value == std::bit_cast<std::uint32_t>(1.5F));
        CHECK(value.after == 7);
    }
    SUBCASE("128 where an int8 stands")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_uint8{128});
        holds_an_int8 value{1};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::result_out_of_range);
        CHECK(checked.offset == size_of_the_tag_head + 1);
        CHECK(value.value == 0);
        auto trusted = cbor::schema::unverified_decode(encoded, value);
        CHECK(trusted);
    }
    SUBCASE("a struct with another count of members")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_uint8{5});
        encoded.resize(encoded.size() + 8);
        holds_a_uint32 value{9, 9};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::incorrect_type);
        CHECK(checked.offset == size_of_the_tag_head);
    }
}

// A decode reads the first item and no byte after it, so a row of items can be read one after the other.
TEST_CASE("decode reads the item at the start and says where it ends")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    const std::size_t size_of_one = encoded.size();
    cbor::schema::encode(encoded, outer{});
    outer first{}, second = one_value;
    auto a = cbor::schema::decode(encoded, first);
    CHECK(a.offset == size_of_one);
    auto b = cbor::schema::decode(std::span{encoded}.subspan(a.offset), second);
    CHECK(b);
    CHECK(first == one_value);
    CHECK(second == outer{});

    std::array<std::byte, 4> too_small{};
    auto refused = cbor::schema::encode(std::span{too_small}, one_value);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::value_too_large);
}

// A NaN keeps its sign and its payload, because the read and the write take its bits.
// The result of an encode into a std::vector says where the item ends, as std::to_chars and std::format_to do.
// A struct of fixed size and a struct of dynamic size have each their own encode, so both are checked, and the
// vector holds an item before the second call.
TEST_CASE("encode into a vector gives the end of the item in the vector")
{
    std::vector<std::byte> only_fixed;
    cbor::schema::encode(only_fixed, nothing{});
    const tagged_with_a_text dynamic{"a name", 3};
    std::vector<std::byte> only_dynamic;
    cbor::schema::encode(only_dynamic, dynamic);

    std::vector<std::byte> grown;
    const cbor::encode_result after_fixed = cbor::schema::encode(grown, nothing{});
    CHECK(after_fixed);
    CHECK(after_fixed.offset == only_fixed.size());
    const cbor::encode_result after_dynamic = cbor::schema::encode(grown, dynamic);
    CHECK(after_dynamic);
    CHECK(after_dynamic.offset == only_fixed.size() + only_dynamic.size());
    CHECK(after_dynamic.offset == grown.size());
}

TEST_CASE("a NaN keeps its bits")
{
    const std::uint64_t nan_with_a_payload =
        std::bit_cast<std::uint64_t>(-std::numeric_limits<double>::quiet_NaN()) | std::uint64_t{5};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_member<double>{std::bit_cast<double>(nan_with_a_payload)});
    one_member<double> back{};
    auto r = cbor::schema::decode(encoded, back);
    CHECK(r);
    CHECK(std::bit_cast<std::uint64_t>(back.value) == nan_with_a_payload);
}

// What cbor::schema writes is plain CBOR: the reader of this library for any CBOR finds each member by its place
// in the arrays.
TEST_CASE("a path reads each member of what cbor::schema wrote")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    std::uint32_t id = 0;
    std::int8_t b = 0;
    bool c = false;
    double price = 0;
    std::int64_t big = 0;
    auto first = cbor::structs::at_path<"$[0]">(encoded, id);
    auto nested = cbor::structs::at_path<"$[1][1]">(encoded, b);
    auto flag = cbor::structs::at_path<"$[1][2]">(encoded, c);
    auto number = cbor::structs::at_path<"$[2]">(encoded, price);
    auto least = cbor::structs::at_path<"$[3]">(encoded, big);
    CHECK(first);
    CHECK(nested);
    CHECK(flag);
    CHECK(number);
    CHECK(least);
    CHECK(id == one_value.id);
    CHECK(b == one_value.in.b);
    CHECK(c);
    CHECK(price == one_value.price);
    CHECK(big == one_value.big);
}

static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(two_texts{"ab", ""}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_numbers{{1, 65535}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_texts{3, {"a", "", "bc"}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_wheels{{{17, 2.5F, true}}, {1, 2, true}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_a_struct_with_a_text{{"a", "b"}, -2}));

static_assert(a_path_reads_what_the_decode_reads());

TEST_CASE("a lot of three cars comes back, and every cut of its bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(a_lot()));
}

// An empty text and an empty array have no content, so the next member starts right after the head.
TEST_CASE("an empty text, an empty array and an empty array of texts come back")
{
    const lot value{};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    lot checked = a_lot(), trusted = a_lot();
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK(first);
    CHECK(second);
    CHECK(checked == value);
    CHECK(trusted == value);

    std::string_view note = "kept";
    auto outside = cbor::schema::at_path<"$.notes[0]", lot>(encoded, note);
    CHECK_FALSE(outside);
    CHECK(outside.ec == cbor::errc::path_not_found);
    CHECK(note.empty());
}

// The declaration of decode says that the members stand in the order of T. The table of this message says
// that the second text starts one byte before the place where the first text ends. The wrong table comes
// from the encode of a second value whose first text is one byte shorter, so the test holds no byte.
TEST_CASE("a member that does not start where the member before it ended is refused in both modes")
{
    std::vector<std::byte> encoded, shorter;
    cbor::schema::encode(encoded, two_texts{"xx", "y"});
    cbor::schema::encode(shorter, two_texts{"x", "y"});
    const std::size_t size_of_the_fixed_part = size_of_the_tag_head + 1 + 2 * size_of_a_count;
    std::ranges::copy(std::span{shorter}.first(size_of_the_fixed_part), encoded.begin());

    two_texts checked{"kept", "kept"}, trusted{"kept", "kept"};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(second.ec == cbor::errc::incorrect_type);
    // The entry of the second text stands after the head of the array and the first entry.
    CHECK(first.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(checked == two_texts{});
    CHECK(trusted == two_texts{});

    // A read of the one member follows the wrong entry. It must stay inside the bytes: the checked mode finds
    // no head of a text there, and the trusted mode finds a length that the message does not hold.
    std::string_view text = "kept";
    auto by_path = cbor::schema::at_path<"$.second", two_texts>(encoded, text);
    auto by_path_trusted = cbor::schema::unverified_at_path<"$.second", two_texts>(encoded, text);
    CHECK_FALSE(by_path);
    CHECK(by_path.ec == cbor::errc::incorrect_type);
    CHECK_FALSE(by_path_trusted);
    CHECK(by_path_trusted.ec == cbor::errc::unexpected_end);
    CHECK(text.empty());
}

// A count comes from the peer. This message claims 60000 numbers and holds two. The claim comes from the
// encode of a value with 60000 numbers.
TEST_CASE("a count that claims more elements than the message holds is refused in both modes")
{
    std::vector<std::byte> encoded, longer;
    cbor::schema::encode(encoded, holds_numbers{{1, 2}});
    cbor::schema::encode(longer, holds_numbers{std::vector<std::uint16_t>(60000)});
    // The head of the struct, its one entry, the tag of the typed array and the head of its byte string.
    const std::size_t size_of_a_tag = 2;
    const std::size_t size_up_to_the_first_number = size_of_the_tag_head + 1 + size_of_a_count + size_of_a_tag + size_of_a_count;
    std::ranges::copy(std::span{longer}.first(size_up_to_the_first_number), encoded.begin());

    holds_numbers checked{{9}}, trusted{{9}};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::unexpected_end);
    CHECK(second.ec == cbor::errc::unexpected_end);
    CHECK(checked.numbers.empty());
    CHECK(trusted.numbers.empty());

    std::uint16_t number = 9;
    auto by_path = cbor::schema::at_path<"$.numbers[59999]", holds_numbers>(encoded, number);
    CHECK_FALSE(by_path);
    CHECK(by_path.ec == cbor::errc::unexpected_end);
    CHECK(number == 0);
}

// An array of texts holds its count twice: before its table and before its elements. The second count of this
// message comes from the encode of three texts, at the place that the two texts have in theirs.
TEST_CASE("two counts of an array that differ are refused by the checked mode, and the trusted mode reads the first")
{
    const holds_texts value{3, {"a", "bc"}};
    std::vector<std::byte> encoded, three;
    cbor::schema::encode(encoded, value);
    cbor::schema::encode(three, holds_texts{3, {"a", "bc", "d"}});
    // The head of the struct, a uint8, one entry, the head of the pair and the first count.
    const std::size_t place_of_the_table = size_of_the_tag_head + 1 + 2 + size_of_a_count + 1 + size_of_a_count;
    const std::size_t place_of_the_second_count = place_of_the_table + 2 * size_of_a_count;
    std::ranges::copy(std::span{three}.subspan(place_of_the_table + 3 * size_of_a_count, size_of_a_count),
                      std::span{encoded}.subspan(place_of_the_second_count).begin());

    holds_texts checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == place_of_the_second_count);
    CHECK(checked == holds_texts{});
    CHECK(second);
    CHECK(trusted == value);
}

// The declarations say what each mode does with a member of another type: the checked mode refuses it at the
// place of its head, and the trusted mode gives some value of the type.
TEST_CASE("a byte string where a text stands is refused by the checked mode, and the trusted mode gives a text")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_bytes{{std::byte{1}, std::byte{2}}});
    holds_a_text checked{"kept"}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(checked.value.empty());
    CHECK(second);
    CHECK(trusted.value.size() == 2);
}

// A std::string_view as a member points into the input, and a std::string holds a copy.
TEST_CASE("a view as a member points into the bytes of the input")
{
    std::vector<char> encoded;
    cbor::schema::encode(encoded, holds_a_text{"a text"});
    holds_a_view value{};
    auto r = cbor::schema::decode(encoded, value);
    REQUIRE(r);
    CHECK(value.value == "a text");
    CHECK(value.value.data() >= encoded.data());
    CHECK(std::to_address(value.value.end()) <= std::to_address(encoded.end()));

    std::array<std::byte, 8> too_small{};
    auto refused = cbor::schema::encode(std::span{too_small}, holds_a_text{"a text"});
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::value_too_large);
}

// What cbor::schema writes for dynamic members is plain CBOR: the reader of this library for any CBOR finds
// each member by its place in the arrays. The lot has two fixed members, then three entries, then its three
// dynamic members; an array of dynamic elements is a pair of a table and the elements. A car has three fixed
// members, then three entries, then its make, its wheels and its model.
TEST_CASE("a path of the plain reader reads the dynamic members of what cbor::schema wrote")
{
    const lot value = a_lot();
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    std::uint32_t id = 0, cc = 0;
    bool is_open = false;
    std::string make, note;
    float pressure = 0;
    auto r1 = cbor::structs::at_path<"$[0]">(encoded, id);
    auto r2 = cbor::structs::at_path<"$[1]">(encoded, is_open);
    auto r3 = cbor::structs::at_path<"$[5][1][0][6]">(encoded, make);
    auto r4 = cbor::structs::at_path<"$[5][1][2][1][1]">(encoded, cc);
    auto r5 = cbor::structs::at_path<"$[5][1][0][7][1][1]">(encoded, pressure);
    auto r6 = cbor::structs::at_path<"$[6][1][2]">(encoded, note);
    CHECK(r1);
    CHECK(r2);
    CHECK(r3);
    CHECK(r4);
    CHECK(r5);
    CHECK(r6);
    CHECK(id == value.id);
    CHECK(is_open);
    CHECK(make == value.cars[0].make);
    CHECK(cc == value.cars[2].motor.cc);
    CHECK(pressure == value.cars[0].wheels[1].air_pressure);
    CHECK(note == value.notes[2]);
}

// The declaration of decode says that encoded may be longer than the item. Two structs of dynamic size stand
// in one buffer here, with one more byte behind them; each mode gives the place behind the item that it read.
TEST_CASE("decode of a struct of dynamic size reads the first item of several and says where it ends")
{
    const lot first = a_lot();
    const lot second{};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, first);
    const std::size_t size_of_the_first = encoded.size();
    cbor::schema::encode(encoded, second);
    const std::size_t size_of_both = encoded.size();
    encoded.push_back(encoded.front());
    lot checked{}, unverified{};
    auto a = cbor::schema::decode(encoded, checked);
    auto b = cbor::schema::unverified_decode(encoded, unverified);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a.offset == size_of_the_first);
    CHECK(b.offset == size_of_the_first);
    CHECK(checked == first);
    CHECK(unverified == first);
    const std::span<const std::byte> rest = std::span<const std::byte>{encoded}.subspan(size_of_the_first);
    auto c = cbor::schema::decode(rest, checked);
    auto d = cbor::schema::unverified_decode(rest, unverified);
    REQUIRE(c);
    REQUIRE(d);
    CHECK(size_of_the_first + c.offset == size_of_both);
    CHECK(size_of_the_first + d.offset == size_of_both);
    CHECK(checked == second);
    CHECK(unverified == second);
}

// The declaration of encode into a span says that it gives value_too_large when the item does not fit. The
// destination is a buffer of exactly each smaller size, so the sanitizer sees a write behind its end.
TEST_CASE("encode of a struct of dynamic size into a span of each size that is too small writes nothing behind it")
{
    const lot value = a_lot();
    std::vector<std::byte> whole;
    cbor::schema::encode(whole, value);
    for (std::size_t size = 0; size < whole.size(); ++size) {
        std::vector<std::byte> destination(size);
        auto refused = cbor::schema::encode(std::span{destination}, value);
        CHECK_FALSE(refused);
        CHECK(refused.ec == cbor::errc::value_too_large);
    }
    std::vector<std::byte> exact(whole.size());
    auto written = cbor::schema::encode(std::span{exact}, value);
    CHECK(written);
    CHECK(written.offset == whole.size());
    CHECK(exact == whole);
}

// The declaration of encode into a range of a fixed size says that it writes the item to the start of the
// range. A std::array of exactly the size of the item gets the bytes that the encode into a vector gives.
TEST_CASE("encode of a struct of fixed size into a std::array of its size gives the bytes of the vector")
{
    constexpr std::size_t size_of_the_item = [] {
        std::vector<std::byte> bytes;
        cbor::schema::encode(bytes, one_value);
        return bytes.size();
    }();
    std::vector<std::byte> in_a_vector;
    cbor::schema::encode(in_a_vector, one_value);
    std::array<std::byte, size_of_the_item> in_an_array{};
    auto written = cbor::schema::encode(in_an_array, one_value);
    CHECK(written);
    CHECK(written.offset == size_of_the_item);
    CHECK(std::ranges::equal(in_an_array, in_a_vector));
}

namespace
{

struct holds_a_variant_of_a_deque {
    std::variant<std::uint8_t, std::deque<std::uint16_t>> one;
    std::uint8_t after;
};

}
CBOR_DEFINE_TYPE(holds_a_variant_of_a_deque, 2009);

// The declaration of encode says that it throws std::invalid_argument for a std::variant that holds no value,
// and that a std::vector then holds what it held before. An emplace whose construction throws leaves the
// variant with no value: a deque longer than its greatest size throws std::length_error. The standard
// library of GCC keeps the old value of a variant whose alternative is a std::string or a std::vector, so the
// alternative is a std::deque. The std::array only gets the throw, because its declaration says nothing of its
// bytes after a throw.
TEST_CASE("encode of a variant that holds no value throws and keeps the vector as it was")
{
    holds_a_variant_of_a_deque value{std::uint8_t{1}, 2};
    CHECK_THROWS_AS(value.one.emplace<1>(std::deque<std::uint16_t>{}.max_size() + 1, std::uint16_t{0}), std::length_error);
    REQUIRE(value.one.valueless_by_exception());
    std::vector<std::byte> destination;
    cbor::schema::encode(destination, holds_a_text{"before"});
    const std::vector<std::byte> as_it_was = destination;
    CHECK_THROWS_AS(cbor::schema::encode(destination, value), std::invalid_argument);
    CHECK(destination == as_it_was);
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, value), std::invalid_argument);
}

namespace
{

struct holds_views_of_texts {
    std::vector<std::string_view> texts;
};

}
CBOR_DEFINE_TYPE(holds_views_of_texts, 2008);

// The declaration of encode says that it throws std::length_error for an item of more bytes than a
// std::uint32_t counts, and that a std::vector then holds what it held before. 65537 views of one text of
// 65536 bytes are more than 2^32 bytes on the wire and take about 1 MB of memory.
TEST_CASE("encode of an item of more bytes than a uint32 counts throws a length error")
{
    const std::string one_text(65536, 'x');
    const holds_views_of_texts value{std::vector<std::string_view>(65537, std::string_view{one_text})};
    std::vector<std::byte> destination;
    cbor::schema::encode(destination, holds_a_text{"before"});
    const std::vector<std::byte> as_it_was = destination;
    CHECK_THROWS_AS(cbor::schema::encode(destination, value), std::length_error);
    CHECK(destination == as_it_was);
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, value), std::length_error);
}

// The declarations of decode, of at_path and of their trusted forms take a view of bytes as well as a
// container that outlives the value. A std::span of the bytes gives the same values, and each view points into
// the bytes.
TEST_CASE("each read into a view takes a std::span of the bytes")
{
    std::vector<char> encoded;
    cbor::schema::encode(encoded, holds_a_text{"a text"});
    const std::span<const char> bytes{encoded};
    const auto points_into_the_bytes = [&](std::string_view text) {
        return text == "a text" && text.data() >= encoded.data() &&
               std::to_address(text.end()) <= std::to_address(encoded.end());
    };
    holds_a_view from_a_span{}, trusted_from_a_vector{}, trusted_from_a_span{};
    CHECK(cbor::schema::decode(bytes, from_a_span));
    CHECK(cbor::schema::unverified_decode(encoded, trusted_from_a_vector));
    CHECK(cbor::schema::unverified_decode(bytes, trusted_from_a_span));
    CHECK(points_into_the_bytes(from_a_span.value));
    CHECK(points_into_the_bytes(trusted_from_a_vector.value));
    CHECK(points_into_the_bytes(trusted_from_a_span.value));

    std::string_view by_a_path, by_a_trusted_path;
    CHECK(cbor::schema::at_path<"$.value", holds_a_text>(bytes, by_a_path));
    CHECK(cbor::schema::unverified_at_path<"$.value", holds_a_text>(bytes, by_a_trusted_path));
    CHECK(points_into_the_bytes(by_a_path));
    CHECK(points_into_the_bytes(by_a_trusted_path));
}

// The declarations of the walk take a view of bytes as well as a container that outlives the call. A walk
// over a std::span and the trusted walk over the vector and over the span give each make of the lot.
TEST_CASE("a walk that gives a view takes a std::span of the bytes, in both modes")
{
    const lot value = a_lot();
    std::vector<char> encoded;
    cbor::schema::encode(encoded, value);
    const std::span<const char> bytes{encoded};
    std::vector<std::string> wanted;
    for (const car &each : value.cars)
        wanted.push_back(each.make);
    std::vector<std::string> from_a_span, trusted_from_a_vector, trusted_from_a_span;
    CHECK(cbor::schema::at_path<"$.cars[*].make", lot>(bytes, [&](std::string_view make) { from_a_span.emplace_back(make); }));
    CHECK(cbor::schema::unverified_at_path<"$.cars[*].make", lot>(
        encoded, [&](std::string_view make) { trusted_from_a_vector.emplace_back(make); }));
    CHECK(cbor::schema::unverified_at_path<"$.cars[*].make", lot>(
        bytes, [&](std::string_view make) { trusted_from_a_span.emplace_back(make); }));
    CHECK(from_a_span == wanted);
    CHECK(trusted_from_a_vector == wanted);
    CHECK(trusted_from_a_span == wanted);
}

