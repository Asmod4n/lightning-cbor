#include "schema_types.hpp"

#include <doctest/doctest.h>

// The same proof by the compiler as for step 2, for a std::array of fixed elements, null, a byte string and
// containers inside containers.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_fixed_arrays{{1, 2, 255}, {{{-1, 2}, {3, -32768}}}, {{{1.5F, -2.5F}, {0.0F, 4.0F}}}, nullptr, {}, {}, -3}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_byte_strings{some_bytes(), 9, {}}));
static_assert([] {
    holds_two_texts_in_an_array value{{"a", ""}};
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(value);
}());

static_assert(a_path_reads_an_element_of_a_std_array());

static_assert(a_path_reads_an_element_of_nested_containers());

// The compiler has a limit of steps, so the larger value of nested containers runs as a test.
TEST_CASE("containers inside containers come back, and every cut of their bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_nested_containers{{"a", "bc"}, {{1, 2}, {}, {65535}}, {{{1, 2}}, {{3, 4}}}}));
}

// A std::span of bytes as a member points into the input, as a std::string_view does.
TEST_CASE("a view of bytes as a member points into the bytes of the input")
{
    const std::vector<std::byte> bytes = some_bytes();
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_byte_strings{bytes, 9, {}});
    holds_a_view_of_bytes value{};
    auto r = cbor::schema::decode(encoded, value);
    REQUIRE(r);
    CHECK(std::ranges::equal(value.viewed, bytes));
    CHECK(value.between == 9);
    CHECK(value.empty.empty());
    CHECK(value.viewed.data() >= encoded.data());
    CHECK(std::to_address(value.viewed.end()) <= std::to_address(encoded.end()));

    std::span<const std::byte> by_path;
    auto p = cbor::schema::at_path<"$.copied", holds_byte_strings>(encoded, by_path);
    CHECK(p);
    CHECK(std::ranges::equal(by_path, bytes));
}

// A std::array has as many places as its type states. A message with another count of elements must be
// refused in both modes, because the trusted mode has no place for a third element either.
TEST_CASE("a std::array of texts refuses another count of elements in both modes")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_texts_in_a_vector{{"a", "b", "c"}});
    holds_two_texts_in_an_array checked{{"kept", "kept"}}, trusted{{"kept", "kept"}};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(second.ec == cbor::errc::incorrect_type);
    // The pair of the table and the elements stands after the head of the struct and its one entry.
    CHECK(first.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(checked == holds_two_texts_in_an_array{});
    CHECK(trusted == holds_two_texts_in_an_array{});
}

// A text and a byte string differ only in their major type. The checked mode tells them apart, and the
// trusted mode gives the bytes.
TEST_CASE("a text where a byte string stands is refused by the checked mode, and the trusted mode gives its bytes")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_text{"abc"});
    holds_copied_bytes checked{some_bytes()}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    CHECK(first.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(checked.value.empty());
    CHECK(second);
    CHECK(trusted.value.size() == 3);
}

// An enumeration stands on the wire as the integer of its underlying type, so it is a fixed member.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_enumerations{color::green, level::low, first_of_them, {color::red, color::green}}));

// The declaration of an enumeration with a fixed underlying type says that every value of that type is a
// value of the enumeration. So a read takes a number that no enumerator names; the program compares it.
TEST_CASE("an enumeration takes every value of its underlying type, and refuses a number of another width")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_the_same_integers{99, -3, 5, {color::green, static_cast<color>(200)}});
    holds_enumerations value{};
    auto r = cbor::schema::decode(encoded, value);
    REQUIRE(r);
    CHECK(std::to_underlying(value.paint) == 99);
    CHECK(value.height == level::low);
    CHECK(std::to_underlying(value.other) == 5);
    CHECK(value.paints == std::vector<color>{color::green, static_cast<color>(200)});

    color paint{};
    auto by_path = cbor::schema::at_path<"$.paints[0]", holds_enumerations>(encoded, paint);
    CHECK(by_path);
    CHECK(paint == color::green);

    // The first member of this message is a number of two bytes where the enumeration has one.
    std::vector<std::byte> wider;
    cbor::schema::encode(wider, holds_fixed_arrays{});
    holds_enumerations refused{color::green, level::high, first_of_them, {}};
    auto wrong = cbor::schema::decode(wider, refused);
    CHECK_FALSE(wrong);
    CHECK(refused == holds_enumerations{});
}

static_assert(the_typed_arrays_come_back<std::uint8_t>());
static_assert(the_typed_arrays_come_back<std::int8_t>());
static_assert(the_typed_arrays_come_back<std::uint16_t>());
static_assert(the_typed_arrays_come_back<std::int16_t>());
static_assert(the_typed_arrays_come_back<std::uint32_t>());
static_assert(the_typed_arrays_come_back<std::int32_t>());
static_assert(the_typed_arrays_come_back<std::uint64_t>());
static_assert(the_typed_arrays_come_back<std::int64_t>());
static_assert(the_typed_arrays_come_back<float>());
static_assert(the_typed_arrays_come_back<double>());

static_assert(a_path_reads_an_element_of_a_typed_array());

// The same test under the sanitizers, where the copy of the bytes is the one of the run time and not the one
// that the compiler runs element by element.
TEST_CASE("a typed array of each element type comes back at run time")
{
    CHECK(the_typed_arrays_come_back<std::uint8_t>());
    CHECK(the_typed_arrays_come_back<std::int16_t>());
    CHECK(the_typed_arrays_come_back<std::uint32_t>());
    CHECK(the_typed_arrays_come_back<std::int64_t>());
    CHECK(the_typed_arrays_come_back<float>());
    CHECK(the_typed_arrays_come_back<double>());
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_typed_arrays<double>{{}, {}, {}, 0}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_typed_arrays<std::uint16_t>{std::vector<std::uint16_t>(1000, 258), {1, 2}, {}, 3}));
}

// A NaN keeps its sign and its payload in a typed array, because the bytes are copied.
TEST_CASE("a NaN in a typed array keeps its bits")
{
    const std::uint32_t nan_with_a_payload = std::bit_cast<std::uint32_t>(-std::numeric_limits<float>::quiet_NaN()) | 5U;
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_floats{{std::bit_cast<float>(nan_with_a_payload)}});
    holds_floats back{};
    auto r = cbor::schema::decode(encoded, back);
    REQUIRE(r);
    REQUIRE(back.values.size() == 1);
    CHECK(std::bit_cast<std::uint32_t>(back.values.front()) == nan_with_a_payload);
}

// The declarations say what each mode does with a typed array of another element type and with a length that
// is no whole count of elements. Seven bytes of doubles-to-be come from a typed array of floats with a longer
// tail: the head of the byte string of a message of bytes says seven, and the tag comes from the floats.
TEST_CASE("the checked mode refuses another tag and a length that holds no whole count of elements")
{
    std::vector<std::byte> floats;
    cbor::schema::encode(floats, holds_floats{{1.5F, 2.5F}});
    holds_doubles as_doubles{{9.0}};
    auto another_tag = cbor::schema::decode(floats, as_doubles);
    CHECK_FALSE(another_tag);
    CHECK(another_tag.ec == cbor::errc::incorrect_type);
    CHECK(another_tag.offset == size_of_the_tag_head + 1 + size_of_a_count);
    CHECK(as_doubles.values.empty());
    // The trusted mode checks only the bounds: eight bytes are one double.
    auto trusted = cbor::schema::unverified_decode(floats, as_doubles);
    CHECK(trusted);
    CHECK(as_doubles.values.size() == 1);

    // Seven bytes under the tag of floats: the bytes come from a byte string of seven, which stands two bytes
    // earlier than the content of a typed array, so the head and the content are spliced after the tag.
    std::vector<std::byte> seven;
    cbor::schema::encode(seven, holds_bytes_of_the_same_place{std::vector<std::byte>(7, std::byte{1})});
    const std::size_t place_of_the_member = size_of_the_tag_head + 1 + size_of_a_count;
    const std::size_t size_of_a_tag = 2;
    std::vector<std::byte> spliced(floats.begin(), floats.begin() + static_cast<std::ptrdiff_t>(place_of_the_member + size_of_a_tag));
    spliced.append_range(std::span{seven}.subspan(place_of_the_member));
    holds_floats checked{{9.0F}}, bounds_only{};
    auto refused = cbor::schema::decode(spliced, checked);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
    CHECK(checked.values.empty());
    auto read = cbor::schema::unverified_decode(spliced, bounds_only);
    CHECK(read);
    CHECK(read.offset == spliced.size());
    CHECK(bounds_only.values.size() == 1);
}

// An optional is null or its value. The compiler runs the round trip and every cut for a struct with each
// optional full and for one with each optional empty.
#if !defined(__clang__)
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_optionals{7, "ab", point{-1, 2}, 9, {std::int16_t{-3}, std::nullopt}}));
#endif
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_optionals{{}, {}, {}, 9, {}}));

static_assert(a_path_goes_through_an_optional());

// A variant is its index and the item of its alternative. The compiler runs the round trip and every cut for
// each alternative.
// Each value is a named local: gcc 15 gives no constant expression for a temporary that holds a std::string or a
// std::variant and stands inside the static_assert.
static_assert([] {
    holds_variants value{std::uint8_t{200}, {true, 1.5}};
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(value);
}());
static_assert([] {
    holds_variants value{std::string{"ab"}, {}};
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(value);
}());
static_assert([] {
    holds_variants value{point{-1, 2}, {false}};
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(value);
}());
static_assert([] {
    holds_variants value{std::monostate{}, {}};
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(value);
}());

// The declaration says that both modes refuse an index that the type does not have, because the index
// selects the read that runs. The message comes from a variant of four alternatives.
TEST_CASE("an index of a variant that the type does not have is refused in both modes")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_variants{point{-1, 2}, {}});
    holds_a_variant_of_two checked{std::string{"kept"}, {true}}, trusted{std::string{"kept"}, {true}};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::result_out_of_range);
    CHECK(second.ec == cbor::errc::result_out_of_range);
    // The variant stands after the head of the struct and its two entries, and its index after its own head.
    CHECK(first.offset == size_of_the_tag_head + 1 + 2 * size_of_a_count + 1);
    CHECK(checked == holds_a_variant_of_two{});
    CHECK(trusted == holds_a_variant_of_two{});
}

namespace
{

// The variant stands after the head of the struct and its two entries.
constexpr std::size_t place_of_the_variant_of_two = size_of_the_tag_head + 1 + 2 * size_of_a_count;

}

// The declaration of decode says that it checks each length. The heads of a variant are an array of two and
// the index. Bytes that end one byte behind the start of the variant end inside these heads, in both modes.
TEST_CASE("a cut inside the heads of a variant is the end of the bytes in both modes")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_variant_of_two{std::string{"a text"}, {true}});
    const std::span<const std::byte> cut = std::span{encoded}.first(place_of_the_variant_of_two + 1);
    holds_a_variant_of_two checked{std::string{"kept"}, {true}}, trusted{std::string{"kept"}, {true}};
    auto first = cbor::schema::decode(cut, checked);
    auto second = cbor::schema::unverified_decode(cut, trusted);
    CHECK_FALSE(first);
    CHECK_FALSE(second);
    CHECK(first.ec == cbor::errc::unexpected_end);
    CHECK(second.ec == cbor::errc::unexpected_end);
    CHECK(first.offset == cut.size());
    CHECK(checked == holds_a_variant_of_two{});
    CHECK(trusted == holds_a_variant_of_two{});
}

// The declaration of the checked mode says that it compares each head. A variant is an array of two with a
// uint8 index first. The checked mode refuses another first head and another head of the index at the place
// of the variant. The new head is the first byte of an encoded true, which is no array and no uint8.
TEST_CASE("a variant with another head or another head of its index is refused by the checked mode")
{
    std::vector<std::byte> of_true;
    cbor::structs::encode(of_true, true);
    for (const std::size_t changed : {std::size_t{0}, std::size_t{1}}) {
        CAPTURE(changed);
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_variant_of_two{std::string{"a text"}, {true}});
        encoded[place_of_the_variant_of_two + changed] = of_true.front();
        holds_a_variant_of_two value{std::string{"kept"}, {true}};
        auto r = cbor::schema::decode(encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
        CHECK(r.offset == place_of_the_variant_of_two);
        CHECK(value == holds_a_variant_of_two{});
    }
}

// The declaration of the checked mode says that it compares each head. An array of texts is a pair of a jump
// table and the texts, and the pair starts with the head of an array of two. The checked mode refuses another
// head at the place of the array. The new head is the first byte of an encoded true.
TEST_CASE("an array of texts with another first head is refused by the checked mode at its place")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_texts{7, {"a", "b"}});
    std::vector<std::string> texts;
    auto of_the_texts = cbor::schema::at_path<"$.texts", holds_texts>(encoded, texts);
    REQUIRE(of_the_texts);
    std::vector<std::byte> of_true;
    cbor::structs::encode(of_true, true);
    encoded[of_the_texts.offset] = of_true.front();
    holds_texts value{1, {"kept"}};
    auto r = cbor::schema::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == of_the_texts.offset);
    CHECK(value == holds_texts{});
}

// A map of the standard library is no constant expression at C++23, so the maps run as a test: a map of
// fixed pairs, a map with texts, a hashed map and a flat map, each full and each empty.
TEST_CASE("each kind of map comes back, and every cut of its bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_maps{
        {{1, {2, -3}}, {65535, {0, 0}}},
        {{"a", {"x", ""}}, {"", {}}, {"longer key", {"y"}}},
        {{7, "seven"}, {70000, ""}},
        {{std::int8_t{-1}, std::uint8_t{1}}, {std::int8_t{2}, std::uint8_t{0}}}}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_maps{}));
}

// The declaration says that a key that the map already holds is refused in both modes. The second pair of
// each message gets the bytes of the first pair, so the test holds no byte.
TEST_CASE("a repeated key of a map is refused in both modes")
{
    SUBCASE("in a map of pairs of fixed size")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_fixed_map{{{1, 10}, {2, 20}}});
        // The head of the struct, its entry and the head of the map; a pair is two numbers of three bytes.
        const std::size_t place_of_the_pairs = size_of_the_tag_head + 1 + size_of_a_count + size_of_a_count;
        const std::size_t size_of_a_pair = 3 + 3;
        std::ranges::copy(std::span{encoded}.subspan(place_of_the_pairs, size_of_a_pair),
                          std::span{encoded}.subspan(place_of_the_pairs + size_of_a_pair).begin());
        holds_a_fixed_map checked{{{9, 9}}}, trusted{{{9, 9}}};
        auto first = cbor::schema::decode(encoded, checked);
        auto second = cbor::schema::unverified_decode(encoded, trusted);
        CHECK_FALSE(first);
        CHECK_FALSE(second);
        CHECK(first.ec == cbor::errc::duplicate_key);
        CHECK(second.ec == cbor::errc::duplicate_key);
        CHECK(first.offset == place_of_the_pairs + size_of_a_pair);
        CHECK(checked.pairs.empty());
        CHECK(trusted.pairs.empty());
    }
    SUBCASE("in a map with texts as keys")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_dynamic_map{{{"a", 10}, {"b", 20}}});
        // The head of the struct, its entry, the head of the pair, a count, two entries, a count; a pair is a
        // text of one byte and a number of three bytes.
        const std::size_t place_of_the_pairs = size_of_the_tag_head + 1 + size_of_a_count + 1 + size_of_a_count + 2 * size_of_a_count + size_of_a_count;
        const std::size_t size_of_a_pair = size_of_a_count + 1 + 3;
        std::ranges::copy(std::span{encoded}.subspan(place_of_the_pairs, size_of_a_pair),
                          std::span{encoded}.subspan(place_of_the_pairs + size_of_a_pair).begin());
        holds_a_dynamic_map checked{{{"kept", 9}}}, trusted{{{"kept", 9}}};
        auto first = cbor::schema::decode(encoded, checked);
        auto second = cbor::schema::unverified_decode(encoded, trusted);
        CHECK_FALSE(first);
        CHECK_FALSE(second);
        CHECK(first.ec == cbor::errc::duplicate_key);
        CHECK(second.ec == cbor::errc::duplicate_key);
        CHECK(first.offset == place_of_the_pairs + size_of_a_pair);
        CHECK(checked.pairs.empty());
        CHECK(trusted.pairs.empty());
    }
}

// The declaration of the checked mode says that it compares each head. The first key of a map of uint16 gets
// the head of a negative number of two bytes, and the checked mode refuses it at the place of the pair.
TEST_CASE("a key of another type in a map of fixed pairs is refused by the checked mode at its pair")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_fixed_map{{{1, 10}, {2, 20}}});
    // The head of the struct, its entry and the head of the map.
    const std::size_t place_of_the_pairs = size_of_the_tag_head + 1 + size_of_a_count + size_of_a_count;
    std::vector<std::byte> of_a_negative_number;
    cbor::structs::encode(of_a_negative_number, std::int16_t{-1000});
    encoded[place_of_the_pairs] = of_a_negative_number.front();
    holds_a_fixed_map value{{{9, 9}}};
    auto r = cbor::schema::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_pairs);
    CHECK(value.pairs.empty());
}

namespace
{

template <std::size_t N> constexpr std::array<std::byte, N> bytes_from(std::uint8_t first)
{
    std::array<std::byte, N> made{};
    for (std::size_t i = 0; i < N; ++i)
        made.at(i) = static_cast<std::byte>(first + i);
    return made;
}

constexpr holds_byte_strings_of_fixed_size a_key_and_a_signature(std::uint8_t first)
{
    return {bytes_from<8>(first), 9, bytes_from<64>(first), {}, bytes_from<24>(first)};
}

}

// A std::array<std::byte, N> is a byte string of N bytes with no tag (owner, 2026-12-08). In cbor::schema it is a
// member of a fixed size, so a struct of such members keeps a fixed size and its members keep their places.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(a_key_and_a_signature(0)));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_containers{
    {bytes_from<4>(0), bytes_from<4>(100)}, bytes_from<2>(7), std::nullopt}));

// At run time the load copies the bytes as one block through a view of other bytes. The compiler allows no such
// view, so a read of bytes of std::uint8_t at compile time must take another path and still give the bytes.
static_assert([] {
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_key_and_a_signature(3));
    std::vector<std::uint8_t> as_numbers;
    for (const std::byte b : encoded)
        as_numbers.push_back(std::to_integer<std::uint8_t>(b));
    holds_byte_strings_of_fixed_size checked{}, trusted{};
    const auto first = cbor::schema::decode(as_numbers, checked);
    const auto second = cbor::schema::unverified_decode(as_numbers, trusted);
    return first && second && checked == a_key_and_a_signature(3) && trusted == a_key_and_a_signature(3);
}());

// The same round trip and cuts at run time, where the load takes the path of the block copy.
TEST_CASE("a struct of byte strings of fixed size comes back and every cut fails at run time")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(a_key_and_a_signature(0)));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(a_key_and_a_signature(250)));
}

TEST_CASE("a struct of byte strings of fixed size has one size for every value, and a path reads each of them")
{
    std::vector<std::byte> first, second;
    cbor::schema::encode(first, a_key_and_a_signature(0));
    cbor::schema::encode(second, a_key_and_a_signature(200));
    CHECK(first.size() == second.size());

    std::array<std::byte, 64> signature{}, signature_trusted{};
    std::array<std::byte, 24> after{};
    auto r1 = cbor::schema::at_path<"$.signature", holds_byte_strings_of_fixed_size>(second, signature);
    auto r2 = cbor::schema::unverified_at_path<"$.signature", holds_byte_strings_of_fixed_size>(second, signature_trusted);
    auto r3 = cbor::schema::at_path<"$.after", holds_byte_strings_of_fixed_size>(second, after);
    CHECK(r1);
    CHECK(r2);
    CHECK(r3);
    CHECK(signature == bytes_from<64>(200));
    CHECK(signature_trusted == bytes_from<64>(200));
    CHECK(after == bytes_from<24>(200));
}

// The head states the count. The checked read compares the head with the type and refuses another count; the
// trusted read does not compare heads, but stays inside the bytes of the message.
TEST_CASE("a byte string of fixed size with another count is refused by the checked read")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, holds_a_key_of_nine_bytes{bytes_from<9>(1)});
    holds_a_key_of_eight_bytes checked{bytes_from<8>(50)}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    CHECK_FALSE(first);
    CHECK(first.ec == cbor::errc::incorrect_type);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    CHECK(second.offset <= encoded.size());
}

// A vector of structs of fixed size takes the byte shuffle when the struct is a run of bytes in memory. A
// std::array of bytes is such a run, so the struct keeps the shuffle, and the bytes of the key must come back.
TEST_CASE("structs with a byte string of fixed size come back from a vector, in both modes")
{
    holds_stamped_keys value;
    for (std::uint8_t i = 0; i < 9; ++i)
        value.keys.push_back(stamped_key{i * 1000U, bytes_from<4>(i), -std::int64_t{i} * 1000003});
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(value));
}

TEST_CASE("replace_at_path overwrites a byte string of fixed size and no other byte")
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, a_key_and_a_signature(0));
    holds_byte_strings_of_fixed_size wanted = a_key_and_a_signature(0);
    wanted.signature = bytes_from<64>(90);
    auto r = cbor::schema::replace_at_path<"$.signature", holds_byte_strings_of_fixed_size>(bytes, bytes_from<64>(90));
    CHECK(r);
    std::vector<std::byte> expected;
    cbor::schema::encode(expected, wanted);
    CHECK(bytes == expected);
}

// Each kind of sequence holds byte strings of fixed size as elements of a fixed size, and each kind is read and
// written by a branch of its own. A member stands after the sequence, so that a cut inside the sequence is seen
// as one.
TEST_CASE("each kind of sequence of byte strings of fixed size comes back, and every cut fails in both modes")
{
    const std::array<std::byte, 4> a = bytes_from<4>(0), b = bytes_from<4>(252), c = bytes_from<4>(100);
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_a_vector{{a, b, c}, 7}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_a_vector{{}, 7}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_a_deque{{a, b, c}, 7}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_a_list{{a, b, c}, 7}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_keys_in_an_array{{a, b, c}, 7}));

    // More elements than the 256 of a block of a typed array, in case a later form reads a deque of them in blocks.
    holds_keys_in_a_deque many{{}, 7};
    for (std::size_t i = 0; i < 300; ++i)
        many.keys.push_back(bytes_from<4>(static_cast<std::uint8_t>(i)));
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, many);
    holds_keys_in_a_deque read{};
    auto r = cbor::schema::decode(encoded, read);
    CHECK(r);
    CHECK(read == many);
}

// A std::span of elements is written as the sequence that it views, and a std::vector reads it.
TEST_CASE("a view of byte strings of fixed size is written as a std::vector of them")
{
    const std::vector<std::array<std::byte, 4>> keys{bytes_from<4>(1), bytes_from<4>(9)};
    std::vector<std::byte> viewed, owned;
    cbor::schema::encode(viewed, holds_a_view_of_keys{keys, 7});
    cbor::schema::encode(owned, holds_keys_in_a_vector{keys, 7});
    CHECK(viewed == owned);
}

// An element of a sequence has a place that the index gives, so a path reads one byte string of the sequence.
TEST_CASE("a path reads one byte string of fixed size out of a sequence")
{
    const holds_keys_in_a_vector in_a_vector{{bytes_from<4>(0), bytes_from<4>(10), bytes_from<4>(20)}, 7};
    const holds_keys_in_an_array in_an_array{{bytes_from<4>(0), bytes_from<4>(10), bytes_from<4>(20)}, 7};
    std::vector<std::byte> first, second;
    cbor::schema::encode(first, in_a_vector);
    cbor::schema::encode(second, in_an_array);
    std::array<std::byte, 4> key{}, last{}, middle{};
    auto r1 = cbor::schema::at_path<"$.keys[1]", holds_keys_in_a_vector>(first, key);
    auto r2 = cbor::schema::at_path<"$.keys[-1]", holds_keys_in_a_vector>(first, last);
    auto r3 = cbor::schema::at_path<"$.keys[1]", holds_keys_in_an_array>(second, middle);
    CHECK(r1);
    CHECK(r2);
    CHECK(r3);
    CHECK(key == bytes_from<4>(10));
    CHECK(last == bytes_from<4>(20));
    CHECK(middle == bytes_from<4>(10));
}
