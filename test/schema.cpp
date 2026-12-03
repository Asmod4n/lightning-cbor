#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <limits>
#include <new>
#include <stdexcept>
#include <flat_map>
#include <unordered_map>
#include <optional>
#include <map>
#include <memory>
#include <algorithm>
#include <span>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <set>
#include <string>
#include <unordered_set>
#include <string_view>
#include <utility>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

struct inner {
    static constexpr cbor::tag tag{2001};
    std::uint16_t a;
    std::int8_t b;
    bool c;
    constexpr bool operator==(const inner &) const = default;
};

struct outer {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    inner in;
    double price;
    std::int64_t big;
    float ratio;
    std::uint8_t small;
    constexpr bool operator==(const outer &) const = default;
};

constexpr outer one_value{70000, {65535, -128, true}, 1.5, std::numeric_limits<std::int64_t>::min(), -0.25F, 255};

// The compiler runs a round trip of a nested struct in both modes, and a read of every cut of its bytes. A
// read outside the bytes is not a constant expression, so the static_assert is a proof for this input.
constexpr bool a_struct_comes_back_and_every_cut_fails_in_both_modes()
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    outer checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    if (!first || !second || checked != one_value || trusted != one_value || first.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        outer a = one_value, b = one_value;
        auto cut = cbor::schema::decode(std::span{encoded}.first(kept), a);
        auto cut_trusted = cbor::schema::unverified_decode(std::span{encoded}.first(kept), b);
        if (cut || cut.ec != cbor::errc::unexpected_end || cut.offset != kept || a != outer{} || cut_trusted ||
            cut_trusted.ec != cbor::errc::unexpected_end || b != outer{})
            return false;
    }
    return true;
}
static_assert(a_struct_comes_back_and_every_cut_fails_in_both_modes());

// The tag number of each struct of this file needs two bytes after the initial byte (RFC 8949, section 3).
constexpr std::size_t size_of_the_tag_head = 3;

template <class T> struct one_member {
    static constexpr cbor::tag tag{2001};
    T value;
};

template <class T> constexpr bool the_value_comes_back(T value)
{
    std::vector<char> encoded;
    cbor::schema::encode(encoded, one_member<T>{value});
    one_member<T> checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    const auto bits = [](T of) { return std::bit_cast<std::array<std::byte, sizeof(T)>>(of); };
    return first && second && bits(checked.value) == bits(value) && bits(trusted.value) == bits(value) &&
           encoded.size() == size_of_the_tag_head + 2 + sizeof(T) - (std::same_as<T, bool> ? 1 : 0);
}

template <class T> constexpr bool the_bounds_of_the_type_come_back()
{
    return the_value_comes_back(std::numeric_limits<T>::min()) && the_value_comes_back(std::numeric_limits<T>::max()) &&
           the_value_comes_back(T{0}) && (std::is_unsigned_v<T> || the_value_comes_back(static_cast<T>(-1)));
}
static_assert(the_bounds_of_the_type_come_back<std::uint8_t>() && the_bounds_of_the_type_come_back<std::int8_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint16_t>() && the_bounds_of_the_type_come_back<std::int16_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint32_t>() && the_bounds_of_the_type_come_back<std::int32_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint64_t>() && the_bounds_of_the_type_come_back<std::int64_t>());
static_assert(the_value_comes_back(true) && the_value_comes_back(false));
static_assert(the_value_comes_back(-0.0) && the_value_comes_back(std::numeric_limits<double>::infinity()) &&
              the_value_comes_back(-std::numeric_limits<float>::infinity()));

struct nothing {
    static constexpr cbor::tag tag{2001};
    constexpr bool operator==(const nothing &) const = default;
};

// A head of an array holds its count in one byte up to 23 members and in two bytes from 24, so these two
// structs stand on the two sides of the place where every offset moves by one.
struct with_23 {
    static constexpr cbor::tag tag{2001};
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    constexpr bool operator==(const with_23 &) const = default;
};
struct with_24 {
    static constexpr cbor::tag tag{2001};
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    bool last;
    constexpr bool operator==(const with_24 &) const = default;
};
struct around_the_border {
    static constexpr cbor::tag tag{2001};
    with_23 before;
    with_24 after;
    std::int16_t end;
    constexpr bool operator==(const around_the_border &) const = default;
};

struct holds_a_uint32 {
    static constexpr cbor::tag tag{2001};
    std::uint32_t value;
    std::uint8_t after;
};
struct holds_a_float {
    static constexpr cbor::tag tag{2001};
    float value;
    std::uint8_t after;
};
struct holds_a_uint8 {
    static constexpr cbor::tag tag{2001};
    std::uint8_t value;
};
struct holds_an_int8 {
    static constexpr cbor::tag tag{2001};
    std::int8_t value;
};

}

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
        CHECK(checked.ec == cbor::errc::value_out_of_range);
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
    CHECK(refused.ec == cbor::errc::output_too_small);
}

// A NaN keeps its sign and its payload, because the read and the write take its bits.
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
    auto first = cbor::at_path<"$[0]">(encoded, id);
    auto nested = cbor::at_path<"$[1][1]">(encoded, b);
    auto flag = cbor::at_path<"$[1][2]">(encoded, c);
    auto number = cbor::at_path<"$[2]">(encoded, price);
    auto least = cbor::at_path<"$[3]">(encoded, big);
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

namespace
{

struct wheel {
    static constexpr cbor::tag tag{2001};
    std::uint16_t diameter;
    float air_pressure;
    bool snow_tires;
    constexpr bool operator==(const wheel &) const = default;
};
struct engine {
    static constexpr cbor::tag tag{2001};
    std::uint16_t horsepower;
    std::uint32_t cc;
    bool uses_gas;
    constexpr bool operator==(const engine &) const = default;
};
struct car {
    static constexpr cbor::tag tag{2001};
    std::string make;
    std::uint8_t seats;
    std::vector<wheel> wheels;
    engine motor;
    std::string model;
    std::int32_t weight;
    constexpr bool operator==(const car &) const = default;
};
struct lot {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    std::vector<car> cars;
    std::vector<std::string> notes;
    std::vector<std::uint16_t> numbers;
    bool is_open;
    constexpr bool operator==(const lot &) const = default;
};

constexpr lot a_lot()
{
    return {7,
            {{"Toyota", 5, {{17, 2.5F, false}, {17, 2.25F, true}}, {150, 1998, true}, "Corolla", -1200},
             {"", 2, {}, {600, 3996, true}, "A model with a longer name", 1500},
             {"Tesla", 4, {{19, 3.0F, false}}, {450, 0, false}, "S", 2100}},
            {"first", "", "third"},
            {1, 65535},
            true};
}

// The compiler runs a round trip in both modes and a read of every cut of the bytes. A read outside the bytes
// is not a constant expression, so each static_assert is a proof for its input. The compiler has a limit of
// steps, so it proves small values of each form, and the lot of three cars runs as a test.
template <class T> constexpr bool the_struct_comes_back_and_every_cut_fails_in_both_modes(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    T checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    if (!first || !second || checked != value || trusted != value ||
        first.offset != encoded.size() || second.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        auto cut = cbor::schema::decode(std::span{encoded}.first(kept), checked);
        auto cut_trusted = cbor::schema::unverified_decode(std::span{encoded}.first(kept), trusted);
        if (cut || cut.ec != cbor::errc::unexpected_end || cut.offset != kept || checked != T{} || cut_trusted ||
            cut_trusted.ec != cbor::errc::unexpected_end || trusted != T{})
            return false;
        checked = value;
        trusted = value;
    }
    return true;
}

struct two_texts {
    static constexpr cbor::tag tag{2001};
    std::string first;
    std::string second;
    constexpr bool operator==(const two_texts &) const = default;
};
struct holds_numbers {
    static constexpr cbor::tag tag{2001};
    std::vector<std::uint16_t> numbers;
    constexpr bool operator==(const holds_numbers &) const = default;
};
struct holds_texts {
    static constexpr cbor::tag tag{2001};
    std::uint8_t before;
    std::vector<std::string> texts;
    constexpr bool operator==(const holds_texts &) const = default;
};
struct holds_wheels {
    static constexpr cbor::tag tag{2001};
    std::vector<wheel> wheels;
    engine motor;
    constexpr bool operator==(const holds_wheels &) const = default;
};
struct holds_a_struct_with_a_text {
    static constexpr cbor::tag tag{2001};
    two_texts texts;
    std::int16_t after;
    constexpr bool operator==(const holds_a_struct_with_a_text &) const = default;
};

static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(two_texts{"ab", ""}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_numbers{{1, 65535}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_texts{3, {"a", "", "bc"}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_wheels{{{17, 2.5F, true}}, {1, 2, true}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_a_struct_with_a_text{{"a", "b"}, -2}));

// A read of one member gives the value that the full decode gives, for a member at each depth, and it reads
// with no decode of the other members. The compiler runs it, so no read leaves the bytes. The bytes are chars,
// because the compiler makes a std::string_view only from chars.
constexpr bool a_path_reads_what_the_decode_reads()
{
    const lot value = a_lot();
    std::vector<char> encoded;
    cbor::schema::encode(encoded, value);
    std::uint32_t id = 0, cc = 0, cc_trusted = 0;
    bool is_open = false, snow = false;
    std::string model;
    std::string_view make, note;
    std::uint16_t number = 0;
    float pressure = 0;
    car second{};
    std::vector<wheel> wheels;
    auto r1 = cbor::schema::at_path<lot, "$.id">(encoded, id);
    auto r2 = cbor::schema::at_path<lot, "$.is_open">(encoded, is_open);
    auto r3 = cbor::schema::at_path<lot, "$.cars[2].motor.cc">(encoded, cc);
    auto r4 = cbor::schema::at_path<lot, "$.cars[1].model">(encoded, model);
    auto r5 = cbor::schema::at_path<lot, "$.cars[0].make">(encoded, make);
    auto r6 = cbor::schema::at_path<lot, "$.notes[-1]">(encoded, note);
    auto r7 = cbor::schema::at_path<lot, "$.numbers[1]">(encoded, number);
    auto r8 = cbor::schema::at_path<lot, "$.cars[0].wheels[1].air_pressure">(encoded, pressure);
    auto r9 = cbor::schema::at_path<lot, "$.cars[1]">(encoded, second);
    auto r10 = cbor::schema::at_path<lot, "$.cars[0].wheels">(encoded, wheels);
    auto r11 = cbor::schema::unverified_at_path<lot, "$.cars[0].motor.cc">(encoded, cc_trusted);
    auto r12 = cbor::schema::at_path<lot, "$['cars'][0]['wheels'][-1].snow_tires">(encoded, snow);
    return r1 && r2 && r3 && r4 && r5 && r6 && r7 && r8 && r9 && r10 && r11 && r12 && id == value.id &&
           is_open && cc == value.cars[2].motor.cc && model == value.cars[1].model && make == value.cars[0].make &&
           note == value.notes[2] && number == value.numbers[1] && pressure == value.cars[0].wheels[1].air_pressure &&
           second == value.cars[1] && wheels == value.cars[0].wheels && cc_trusted == value.cars[0].motor.cc && snow;
}
static_assert(a_path_reads_what_the_decode_reads());

struct holds_bytes {
    static constexpr cbor::tag tag{2001};
    std::vector<std::byte> value;
};
struct holds_a_text {
    static constexpr cbor::tag tag{2001};
    std::string value;
};
struct holds_a_view {
    static constexpr cbor::tag tag{2001};
    std::string_view value;
};

// The count of bytes of an item of four more bytes: the head of a text, of an array, and an entry of a table.
constexpr std::size_t size_of_a_count = 5;

}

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
    auto outside = cbor::schema::at_path<lot, "$.notes[0]">(encoded, note);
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
    auto by_path = cbor::schema::at_path<two_texts, "$.second">(encoded, text);
    auto by_path_trusted = cbor::schema::unverified_at_path<two_texts, "$.second">(encoded, text);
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
    auto by_path = cbor::schema::at_path<holds_numbers, "$.numbers[59999]">(encoded, number);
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
    CHECK(refused.ec == cbor::errc::output_too_small);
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
    auto r1 = cbor::at_path<"$[0]">(encoded, id);
    auto r2 = cbor::at_path<"$[1]">(encoded, is_open);
    auto r3 = cbor::at_path<"$[5][1][0][6]">(encoded, make);
    auto r4 = cbor::at_path<"$[5][1][2][1][1]">(encoded, cc);
    auto r5 = cbor::at_path<"$[5][1][0][7][1][1]">(encoded, pressure);
    auto r6 = cbor::at_path<"$[6][1][2]">(encoded, note);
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

namespace
{

struct point {
    static constexpr cbor::tag tag{2001};
    std::int16_t x;
    std::int16_t y;
    constexpr bool operator==(const point &) const = default;
};
struct holds_fixed_arrays {
    static constexpr cbor::tag tag{2001};
    std::array<std::uint8_t, 3> small;
    std::array<point, 2> points;
    std::array<std::array<float, 2>, 2> grid;
    std::nullptr_t nothing;
    std::monostate also_nothing;
    std::array<bool, 0> empty;
    std::int8_t after;
    constexpr bool operator==(const holds_fixed_arrays &) const = default;
};
struct holds_byte_strings {
    static constexpr cbor::tag tag{2001};
    std::vector<std::byte> copied;
    std::uint8_t between;
    std::vector<std::byte> empty;
    constexpr bool operator==(const holds_byte_strings &) const = default;
};
struct holds_a_view_of_bytes {
    static constexpr cbor::tag tag{2001};
    std::span<const std::byte> viewed;
    std::uint8_t between;
    std::span<const std::byte> empty;
};
struct holds_nested_containers {
    static constexpr cbor::tag tag{2001};
    std::array<std::string, 2> names;
    std::vector<std::vector<std::uint16_t>> rows;
    std::vector<std::array<std::uint8_t, 2>> pairs;
    constexpr bool operator==(const holds_nested_containers &) const = default;
};
struct holds_two_texts_in_an_array {
    static constexpr cbor::tag tag{2001};
    std::array<std::string, 2> texts;
    constexpr bool operator==(const holds_two_texts_in_an_array &) const = default;
};
struct holds_texts_in_a_vector {
    static constexpr cbor::tag tag{2001};
    std::vector<std::string> texts;
};
struct holds_copied_bytes {
    static constexpr cbor::tag tag{2001};
    std::vector<std::byte> value;
};

constexpr std::vector<std::byte> some_bytes()
{
    return {std::byte{0}, std::byte{255}, std::byte{7}};
}

// The same proof by the compiler as for step 2, for a std::array of fixed elements, null, a byte string and
// containers inside containers.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_fixed_arrays{{1, 2, 255}, {{{-1, 2}, {3, -32768}}}, {{{1.5F, -2.5F}, {0.0F, 4.0F}}}, nullptr, {}, {}, -3}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_byte_strings{some_bytes(), 9, {}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_two_texts_in_an_array{{"a", ""}}));

// A std::array of fixed elements is a fixed member, so its elements have places that the compiler knows, and
// a path reads one of them. An index outside of the std::array does not compile, which a test of its own shows.
constexpr bool a_path_reads_an_element_of_a_std_array()
{
    const holds_fixed_arrays value{{1, 2, 255}, {{{-1, 2}, {3, -32768}}}, {{{1.5F, -2.5F}, {0.0F, 4.0F}}}, nullptr, {}, {}, -3};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    std::uint8_t last = 0;
    std::int16_t y = 0;
    float corner = 0, corner_trusted = 0;
    std::int8_t after = 0;
    auto r1 = cbor::schema::at_path<holds_fixed_arrays, "$.small[-1]">(encoded, last);
    auto r2 = cbor::schema::at_path<holds_fixed_arrays, "$.points[1].y">(encoded, y);
    auto r3 = cbor::schema::at_path<holds_fixed_arrays, "$.grid[0][1]">(encoded, corner);
    auto r4 = cbor::schema::unverified_at_path<holds_fixed_arrays, "$.grid[1][1]">(encoded, corner_trusted);
    auto r5 = cbor::schema::at_path<holds_fixed_arrays, "$.after">(encoded, after);
    return r1 && r2 && r3 && r4 && r5 && last == 255 && y == -32768 && corner == -2.5F && corner_trusted == 4.0F && after == -3;
}
static_assert(a_path_reads_an_element_of_a_std_array());

constexpr bool a_path_reads_an_element_of_nested_containers()
{
    const holds_nested_containers value{{"a", "bc"}, {{1, 2}, {}, {65535}}, {{{1, 2}}, {{3, 4}}}};
    std::vector<char> encoded;
    cbor::schema::encode(encoded, value);
    std::string_view name;
    std::uint16_t number = 0;
    std::uint8_t of_a_pair = 0;
    auto r1 = cbor::schema::at_path<holds_nested_containers, "$.names[1]">(encoded, name);
    auto r2 = cbor::schema::at_path<holds_nested_containers, "$.rows[2][0]">(encoded, number);
    auto r3 = cbor::schema::at_path<holds_nested_containers, "$.pairs[1][0]">(encoded, of_a_pair);
    return r1 && r2 && r3 && name == "bc" && number == 65535 && of_a_pair == 3;
}
static_assert(a_path_reads_an_element_of_nested_containers());

}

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
    auto p = cbor::schema::at_path<holds_byte_strings, "$.copied">(encoded, by_path);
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

namespace
{

enum class color : std::uint8_t { red, green = 7 };
enum class level : std::int16_t { low = -3, high = 3 };
enum unscoped_with_a_type : std::uint32_t { first_of_them = 70000 };

struct holds_enumerations {
    static constexpr cbor::tag tag{2001};
    color paint;
    level height;
    unscoped_with_a_type other;
    std::vector<color> paints;
    constexpr bool operator==(const holds_enumerations &) const = default;
};
struct holds_the_same_integers {
    static constexpr cbor::tag tag{2001};
    std::uint8_t paint;
    std::int16_t height;
    std::uint32_t other;
    std::vector<color> paints;
};

// An enumeration stands on the wire as the integer of its underlying type, so it is a fixed member.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_enumerations{color::green, level::low, first_of_them, {color::red, color::green}}));

}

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
    auto by_path = cbor::schema::at_path<holds_enumerations, "$.paints[0]">(encoded, paint);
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

namespace
{

template <class E> struct holds_typed_arrays {
    static constexpr cbor::tag tag{2001};
    std::vector<E> many;
    std::array<E, 2> two;
    std::array<E, 0> none;
    std::uint8_t after;
    constexpr bool operator==(const holds_typed_arrays &) const = default;
};

// A std::vector and a std::array of numbers are one byte string each, in little endian. The compiler runs the
// round trip and every cut for the least and the greatest value of each element type. The compiler has a
// limit of steps, so each type has a proof of its own, and the empty containers run as a test.
template <class E> constexpr bool the_typed_arrays_come_back()
{
    const E least = std::numeric_limits<E>::lowest();
    const E greatest = std::numeric_limits<E>::max();
    return the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_typed_arrays<E>{{least, greatest}, {greatest, least}, {}, 9});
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

constexpr bool a_path_reads_an_element_of_a_typed_array()
{
    holds_typed_arrays<std::int32_t> value{{-1, 70000, 3}, {4, -5}, {}, 9};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    std::int32_t of_the_vector = 0, last_of_the_vector = 0, of_the_array = 0, outside = 7;
    auto r1 = cbor::schema::at_path<holds_typed_arrays<std::int32_t>, "$.many[1]">(encoded, of_the_vector);
    auto r2 = cbor::schema::unverified_at_path<holds_typed_arrays<std::int32_t>, "$.many[-1]">(encoded, last_of_the_vector);
    auto r3 = cbor::schema::at_path<holds_typed_arrays<std::int32_t>, "$.two[1]">(encoded, of_the_array);
    auto r4 = cbor::schema::at_path<holds_typed_arrays<std::int32_t>, "$.many[3]">(encoded, outside);
    return r1 && r2 && r3 && of_the_vector == 70000 && last_of_the_vector == 3 && of_the_array == -5 && !r4 &&
           r4.ec == cbor::errc::path_not_found && outside == 0;
}
static_assert(a_path_reads_an_element_of_a_typed_array());

struct holds_floats {
    static constexpr cbor::tag tag{2001};
    std::vector<float> values;
    constexpr bool operator==(const holds_floats &) const = default;
};
struct holds_bytes_of_the_same_place {
    static constexpr cbor::tag tag{2001};
    std::vector<std::byte> values;
};
struct holds_doubles {
    static constexpr cbor::tag tag{2001};
    std::vector<double> values;
};

}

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
    CHECK(a_path_reads_an_element_of_a_typed_array());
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

namespace
{

struct holds_optionals {
    static constexpr cbor::tag tag{2001};
    std::optional<std::uint32_t> number;
    std::optional<std::string> text;
    std::optional<point> place;
    std::uint8_t after;
    std::vector<std::optional<std::int16_t>> list;
    constexpr bool operator==(const holds_optionals &) const = default;
};

// An optional is null or its value. The compiler runs the round trip and every cut for a struct with each
// optional full and for one with each optional empty.
#if !defined(__clang__)
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_optionals{7, "ab", point{-1, 2}, 9, {std::int16_t{-3}, std::nullopt}}));
#endif
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_optionals{{}, {}, {}, 9, {}}));

// A path goes through an optional that holds a value, also where the optional is its last member and the
// value is no optional, and finds nothing behind an optional that is empty.
constexpr bool a_path_goes_through_an_optional()
{
    std::vector<char> full, empty;
    cbor::schema::encode(full, holds_optionals{7, "ab", point{-1, 2}, 9, {std::int16_t{-3}, std::nullopt}});
    cbor::schema::encode(empty, holds_optionals{{}, {}, {}, 9, {}});
    std::int16_t y = 0, no_y = 5;
    std::optional<std::uint32_t> number, no_number = 3;
    std::string_view text;
    std::optional<std::int16_t> second = std::int16_t{1};
    auto r1 = cbor::schema::at_path<holds_optionals, "$.place.y">(full, y);
    auto r2 = cbor::schema::at_path<holds_optionals, "$.number">(full, number);
    auto r3 = cbor::schema::at_path<holds_optionals, "$.text">(full, text);
    auto r4 = cbor::schema::at_path<holds_optionals, "$.list[1]">(full, second);
    auto r5 = cbor::schema::at_path<holds_optionals, "$.place.y">(empty, no_y);
    auto r6 = cbor::schema::at_path<holds_optionals, "$.number">(empty, no_number);
    return r1 && r2 && r3 && r4 && y == 2 && number == 7U && text == "ab" && !second && !r5 &&
           r5.ec == cbor::errc::path_not_found && no_y == 0 && r6 && !no_number;
}
static_assert(a_path_goes_through_an_optional());

struct holds_variants {
    static constexpr cbor::tag tag{2001};
    std::variant<std::uint8_t, std::string, point, std::monostate> one;
    std::vector<std::variant<bool, double>> many;
    constexpr bool operator==(const holds_variants &) const = default;
};
struct holds_a_variant_of_two {
    static constexpr cbor::tag tag{2001};
    std::variant<std::uint8_t, std::string> one;
    std::vector<std::variant<bool, double>> many;
    constexpr bool operator==(const holds_a_variant_of_two &) const = default;
};

// A variant is its index and the item of its alternative. The compiler runs the round trip and every cut for
// each alternative.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_variants{std::uint8_t{200}, {true, 1.5}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_variants{std::string{"ab"}, {}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_variants{point{-1, 2}, {false}}));
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_variants{std::monostate{}, {}}));

struct holds_maps {
    static constexpr cbor::tag tag{2001};
    std::map<std::uint16_t, point> fixed;
    std::map<std::string, std::vector<std::string>> dynamic;
    std::unordered_map<std::uint32_t, std::string> hashed;
    std::flat_map<std::int8_t, std::uint8_t> flat;
    bool operator==(const holds_maps &) const = default;
};
struct holds_a_fixed_map {
    static constexpr cbor::tag tag{2001};
    std::map<std::uint16_t, std::uint16_t> pairs;
    bool operator==(const holds_a_fixed_map &) const = default;
};
struct holds_a_dynamic_map {
    static constexpr cbor::tag tag{2001};
    std::map<std::string, std::uint16_t> pairs;
    bool operator==(const holds_a_dynamic_map &) const = default;
};

}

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
    CHECK(first.ec == cbor::errc::value_out_of_range);
    CHECK(second.ec == cbor::errc::value_out_of_range);
    // The variant stands after the head of the struct and its two entries, and its index after its own head.
    CHECK(first.offset == size_of_the_tag_head + 1 + 2 * size_of_a_count + 1);
    CHECK(checked == holds_a_variant_of_two{});
    CHECK(trusted == holds_a_variant_of_two{});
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

namespace
{

struct holds_tuples {
    static constexpr cbor::tag tag{2001};
    std::pair<std::uint16_t, std::string> named;
    std::tuple<std::string, std::int8_t, std::vector<std::uint16_t>, std::string, double> mixed;
    std::pair<std::uint8_t, bool> fixed;
    std::tuple<> none;
    std::vector<std::pair<std::string, std::uint8_t>> list;
    constexpr bool operator==(const holds_tuples &) const = default;
};
struct holds_a_pair {
    static constexpr cbor::tag tag{2001};
    std::pair<std::uint16_t, std::string> named;
};
struct holds_a_tuple_of_three {
    static constexpr cbor::tag tag{2001};
    std::tuple<std::uint16_t, std::string, std::uint8_t> named;
    constexpr bool operator==(const holds_a_tuple_of_three &) const = default;
};

constexpr holds_tuples some_tuples()
{
    return {{7, "ab"}, {"c", std::int8_t{-2}, {1, 65535}, "de", 1.5}, {200, true}, {}, {{"x", 1}, {"", 2}}};
}

// A std::pair and a std::tuple are an array of their elements in the order of the declaration. The compiler
// runs the round trip and every cut; it has a limit of steps, so the value is small.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_a_tuple_of_three{{7, "a", 200}}));

// An index of a path selects the element that std::get selects, also behind a text and a container of numbers,
// and from the end when it is negative.
constexpr bool a_path_reads_an_element_of_a_tuple()
{
    std::vector<char> encoded;
    cbor::schema::encode(encoded, some_tuples());
    std::string_view second_of_the_pair, fourth, of_the_list;
    std::uint16_t first_of_the_pair = 0, number = 0;
    double last = 0;
    bool flag = false;
    auto r1 = cbor::schema::at_path<holds_tuples, "$.named[0]">(encoded, first_of_the_pair);
    auto r2 = cbor::schema::at_path<holds_tuples, "$.named[1]">(encoded, second_of_the_pair);
    auto r3 = cbor::schema::at_path<holds_tuples, "$.mixed[3]">(encoded, fourth);
    auto r4 = cbor::schema::unverified_at_path<holds_tuples, "$.mixed[-1]">(encoded, last);
    auto r5 = cbor::schema::at_path<holds_tuples, "$.mixed[2][1]">(encoded, number);
    auto r6 = cbor::schema::at_path<holds_tuples, "$.fixed[1]">(encoded, flag);
    auto r7 = cbor::schema::at_path<holds_tuples, "$.list[0][0]">(encoded, of_the_list);
    return r1 && r2 && r3 && r4 && r5 && r6 && r7 && first_of_the_pair == 7 && second_of_the_pair == "ab" &&
           fourth == "de" && last == 1.5 && number == 65535 && flag && of_the_list == "x";
}
static_assert(a_path_reads_an_element_of_a_tuple());

}

TEST_CASE("a pair and a tuple come back, and every cut of their bytes fails in both modes")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(some_tuples()));
    CHECK(a_path_reads_an_element_of_a_tuple());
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

namespace
{

struct holds_a_tuple_with_every_kind {
    static constexpr cbor::tag tag{2001};
    std::tuple<std::vector<std::string>, std::optional<std::string>, std::optional<std::string>,
               std::variant<std::uint8_t, std::string>, std::map<std::string, std::uint8_t>, two_texts,
               std::vector<std::vector<std::uint16_t>>, std::array<std::string, 2>, std::uint16_t>
        all;
    std::uint8_t after;
};

}

// A path into a std::tuple passes the elements before its index and reads none of their content. The last
// element stands behind an element of each kind of dynamic size: an array of texts, a full and an empty
// optional, a variant, a map with texts, a struct with texts, an array of arrays and a std::array of texts.
// A std::map is no constant expression at C++23, so this runs as a test.
TEST_CASE("a path into a tuple passes an element of each kind of dynamic size")
{
    std::vector<std::byte> encoded, with_empty_containers;
    cbor::schema::encode(encoded,
                         holds_a_tuple_with_every_kind{{{"a", "bc"}, "full", {}, std::string{"chosen"}, {{"k", 1}, {"l", 2}},
                                                        {"x", "yz"}, {{1, 2}, {}, {3}}, {"p", "q"}, 4660},
                                                       9});
    cbor::schema::encode(with_empty_containers, holds_a_tuple_with_every_kind{{{}, {}, {}, {}, {}, {}, {}, {}, 22136}, 9});
    std::uint16_t last = 0, last_trusted = 0, last_behind_empty = 0;
    auto r1 = cbor::schema::at_path<holds_a_tuple_with_every_kind, "$.all[8]">(encoded, last);
    auto r2 = cbor::schema::unverified_at_path<holds_a_tuple_with_every_kind, "$.all[-1]">(encoded, last_trusted);
    auto r3 = cbor::schema::at_path<holds_a_tuple_with_every_kind, "$.all[8]">(with_empty_containers, last_behind_empty);
    CHECK(r1);
    CHECK(r2);
    CHECK(r3);
    CHECK(last == 4660);
    CHECK(last_trusted == 4660);
    CHECK(last_behind_empty == 22136);

    // Every cut of the bytes before the last element must end the read with no read outside of them.
    for (std::size_t kept = 0; kept + 4 < encoded.size(); ++kept) {
        std::uint16_t cut = 7;
        auto r = cbor::schema::at_path<holds_a_tuple_with_every_kind, "$.all[8]">(std::span{encoded}.first(kept), cut);
        CHECK_FALSE(r);
        CHECK(cut == 0);
    }
}

namespace
{

struct tagged_point {
    static constexpr cbor::tag tag{1703};
    std::int16_t x;
    std::int16_t y;
    constexpr bool operator==(const tagged_point &) const = default;
};
// The head of this tag has five bytes, where the head of the tag above has three.
struct tagged_with_a_text {
    static constexpr cbor::tag tag{70000};
    std::string name;
    std::uint8_t after;
    constexpr bool operator==(const tagged_with_a_text &) const = default;
};
struct holds_tagged_structs {
    static constexpr cbor::tag tag{2001};
    tagged_point point;
    tagged_with_a_text named;
    std::vector<tagged_point> points;
    std::uint8_t after;
    constexpr bool operator==(const holds_tagged_structs &) const = default;
};
struct holds_tagged_items {
    static constexpr cbor::tag tag{2001};
    cbor::tagged_item<1705, std::uint32_t> number;
    cbor::tagged_item<4294967296, std::string> text;
    std::uint8_t after;
    constexpr bool operator==(const holds_tagged_items &) const = default;
};
struct holds_another_tagged_item {
    static constexpr cbor::tag tag{2001};
    cbor::tagged_item<1707, std::uint32_t> number;
    cbor::tagged_item<4294967296, std::string> text;
    std::uint8_t after;
    constexpr bool operator==(const holds_another_tagged_item &) const = default;
};
struct holds_a_time_and_a_date {
    static constexpr cbor::tag tag{2001};
    std::chrono::sys_seconds when;
    std::chrono::year_month_day day;
    std::uint8_t after;
    constexpr bool operator==(const holds_a_time_and_a_date &) const = default;
};
struct holds_a_date {
    static constexpr cbor::tag tag{2001};
    std::chrono::year_month_day day;
};
struct holds_an_int32 {
    static constexpr cbor::tag tag{2001};
    cbor::tagged_item<1705, std::int32_t> number;
};
struct holds_a_date_and_a_text {
    static constexpr cbor::tag tag{2001};
    std::string text;
    std::chrono::year_month_day day;
};

constexpr std::chrono::year_month_day a_date(int year, unsigned month, unsigned day)
{
    return std::chrono::year{year} / std::chrono::month{month} / std::chrono::day{day};
}
constexpr std::chrono::sys_seconds seconds_since_the_epoch(std::int64_t count)
{
    return std::chrono::sys_seconds{std::chrono::seconds{count}};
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

// A cbor::tagged_item takes no number that a type of the standard library owns in this library, none of the
// tags of shared values, not tag 55799 and none of the numbers that the registry of IANA calls always
// invalid. The list is written from the registry (iana.org/assignments/cbor-tags) and from RFC 8746.
template <std::uint64_t Number>
concept is_taken_as_a_tag = requires { typename cbor::tagged_item<Number, std::uint32_t>; };
static_assert(!is_taken_as_a_tag<0> && !is_taken_as_a_tag<1> && !is_taken_as_a_tag<2> && !is_taken_as_a_tag<3>);
static_assert(!is_taken_as_a_tag<24> && !is_taken_as_a_tag<28> && !is_taken_as_a_tag<29>);
static_assert(!is_taken_as_a_tag<64> && !is_taken_as_a_tag<76> && !is_taken_as_a_tag<87>);
static_assert(!is_taken_as_a_tag<100> && !is_taken_as_a_tag<258> && !is_taken_as_a_tag<1001> && !is_taken_as_a_tag<1002>);
static_assert(!is_taken_as_a_tag<1004> && !is_taken_as_a_tag<21334> && !is_taken_as_a_tag<55799>);
static_assert(!is_taken_as_a_tag<65535> && !is_taken_as_a_tag<4294967295> && !is_taken_as_a_tag<18446744073709551615U>);
static_assert(is_taken_as_a_tag<63> && is_taken_as_a_tag<88> && is_taken_as_a_tag<1703> && is_taken_as_a_tag<65536>);

constexpr bool a_path_reads_a_member_of_a_tagged_struct()
{
    std::vector<char> encoded, times;
    cbor::schema::encode(encoded, holds_tagged_structs{{-1, 2}, {"name", 3}, {{4, -5}, {6, 7}}, 8});
    cbor::schema::encode(times, holds_a_time_and_a_date{seconds_since_the_epoch(86400), a_date(2026, 12, 3), 9});
    std::int16_t y = 0, x = 0;
    std::string_view name;
    std::chrono::sys_seconds when{};
    std::chrono::year_month_day day{};
    auto r1 = cbor::schema::at_path<holds_tagged_structs, "$.point.y">(encoded, y);
    auto r2 = cbor::schema::at_path<holds_tagged_structs, "$.named.name">(encoded, name);
    auto r3 = cbor::schema::at_path<holds_tagged_structs, "$.points[1].x">(encoded, x);
    auto r4 = cbor::schema::at_path<holds_a_time_and_a_date, "$.when">(times, when);
    auto r5 = cbor::schema::unverified_at_path<holds_a_time_and_a_date, "$.day">(times, day);
    return r1 && r2 && r3 && r4 && r5 && y == 2 && name == "name" && x == 6 && when == seconds_since_the_epoch(86400) &&
           day == a_date(2026, 12, 3);
}
static_assert(a_path_reads_a_member_of_a_tagged_struct());

}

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
    std::vector<std::byte> encoded, number;
    cbor::schema::encode(encoded, holds_a_date{a_date(2000, 1, 1)});
    cbor::schema::encode(number, holds_an_int32{{std::numeric_limits<std::int32_t>::min()}});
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
    CHECK(first.ec == cbor::errc::value_out_of_range);
    CHECK(first.offset == place_of_the_days);
    CHECK(second);
    CHECK(trusted.day.ok());
    CHECK(trusted.day == std::chrono::year::min() / std::chrono::January / 1);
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

namespace
{

struct holds_containers_for_an_index {
    static constexpr cbor::tag tag{2001};
    std::vector<car> cars;
    std::vector<std::uint16_t> numbers;
    std::array<std::int32_t, 3> three;
    std::array<point, 2> points;
    std::vector<std::vector<std::string>> rows;
    constexpr bool operator==(const holds_containers_for_an_index &) const = default;
};

constexpr holds_containers_for_an_index some_containers()
{
    return {{{"A", 1, {}, {1, 2, true}, "a", 1}, {"B", 2, {{17, 2.5F, true}}, {3, 4, false}, "b", 2}, {"C", 3, {}, {5, 6, true}, "c", 3}},
            {10, 20, 30, 40},
            {-1, 0, 1},
            {{{1, 2}, {3, 4}}},
            {{"x"}, {}, {"y", "z"}}};
}

// A pair of braces in the brackets of a path takes its index from an argument of the call. For each element
// of each kind of container, the read with the index as an argument gives what the full value holds, with an
// index from the start and with an index from the end.
constexpr bool an_index_of_the_run_time_reads_each_element()
{
    const holds_containers_for_an_index value = some_containers();
    std::vector<char> encoded;
    cbor::schema::encode(encoded, value);
    using root = holds_containers_for_an_index;
    for (std::size_t i = 0; i < value.cars.size(); ++i) {
        std::uint32_t cc = 0;
        std::string_view make;
        const std::int64_t from_the_end = static_cast<std::int64_t>(i) - static_cast<std::int64_t>(value.cars.size());
        auto r1 = cbor::schema::at_path<root, "$.cars[{}].motor.cc">(encoded, cc, i);
        auto r2 = cbor::schema::unverified_at_path<root, "$.cars[{}].make">(encoded, make, from_the_end);
        if (!r1 || !r2 || cc != value.cars[i].motor.cc || make != value.cars[i].make)
            return false;
    }
    for (std::size_t i = 0; i < value.numbers.size(); ++i) {
        std::uint16_t number = 0;
        auto r = cbor::schema::at_path<root, "$.numbers[{}]">(encoded, number, i);
        if (!r || number != value.numbers[i])
            return false;
    }
    for (std::uint8_t i = 0; i < value.three.size(); ++i) {
        std::int32_t number = 7;
        auto r = cbor::schema::at_path<root, "$.three[{}]">(encoded, number, i);
        if (!r || number != value.three[i])
            return false;
    }
    for (int i = 0; i < 2; ++i) {
        std::int16_t y = 0;
        auto r = cbor::schema::at_path<root, "$.points[{}].y">(encoded, y, i);
        if (!r || y != value.points[static_cast<std::size_t>(i)].y)
            return false;
    }
    std::string_view last;
    auto two = cbor::schema::at_path<root, "$.rows[{}][{}]">(encoded, last, 2U, -1);
    auto mixed = cbor::schema::at_path<root, "$.rows[2][{}]">(encoded, last, 1);
    return two && mixed && last == "z";
}
static_assert(an_index_of_the_run_time_reads_each_element());

template <class Root, class Index> concept takes_one_index = requires(const std::vector<std::byte> &encoded, std::uint16_t &value, Index index) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value, index);
};
template <class Root> concept takes_no_index = requires(const std::vector<std::byte> &encoded, std::uint16_t &value) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value);
};
template <class Root> concept takes_two_indices = requires(const std::vector<std::byte> &encoded, std::uint16_t &value) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value, 1, 2);
};
// The declaration says that a count of indices that is not the count of pairs of braces does not compile, and
// an index is an integer: no bool, no character and no floating-point number.
static_assert(takes_one_index<holds_containers_for_an_index, std::size_t> &&
              takes_one_index<holds_containers_for_an_index, std::int8_t>);
static_assert(!takes_no_index<holds_containers_for_an_index> && !takes_two_indices<holds_containers_for_an_index>);
static_assert(!takes_one_index<holds_containers_for_an_index, bool> &&
              !takes_one_index<holds_containers_for_an_index, char> &&
              !takes_one_index<holds_containers_for_an_index, double>);

}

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
        auto r1 = cbor::schema::at_path<root, "$.numbers[{}]">(encoded, number, outside);
        auto r2 = cbor::schema::unverified_at_path<root, "$.numbers[{}]">(encoded, number, outside);
        auto r3 = cbor::schema::at_path<root, "$.three[{}]">(encoded, of_the_array, outside);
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
    auto greatest = cbor::schema::at_path<root, "$.cars[{}].motor.cc">(encoded, cc, std::numeric_limits<std::uint64_t>::max());
    CHECK_FALSE(greatest);
    CHECK(greatest.ec == cbor::errc::path_not_found);
    for (const int index : {0, -1}) {
        auto of_nothing = cbor::schema::at_path<root, "$.cars[{}].motor.cc">(empty, cc, index);
        CHECK_FALSE(of_nothing);
        CHECK(of_nothing.ec == cbor::errc::path_not_found);
    }
    // The last and the first element, counted from the end.
    std::uint16_t number = 0;
    auto last = cbor::schema::at_path<root, "$.numbers[{}]">(encoded, number, -1);
    CHECK(last);
    CHECK(number == 40);
    auto first = cbor::schema::at_path<root, "$.numbers[{}]">(encoded, number, -4);
    CHECK(first);
    CHECK(number == 10);
}

namespace
{

struct holds_sets {
    static constexpr cbor::tag tag{2001};
    std::set<std::uint16_t> numbers;
    std::set<std::string> texts;
    std::unordered_set<std::int32_t> hashed;
    std::vector<std::set<std::uint8_t>> many;
    std::uint8_t after;
    bool operator==(const holds_sets &) const = default;
};
struct holds_a_set_of_numbers {
    static constexpr cbor::tag tag{2001};
    std::set<std::uint16_t> numbers;
    bool operator==(const holds_a_set_of_numbers &) const = default;
};
struct holds_a_set_of_texts {
    static constexpr cbor::tag tag{2001};
    std::set<std::string> texts;
    bool operator==(const holds_a_set_of_texts &) const = default;
};
struct holds_an_array_of_items {
    static constexpr cbor::tag tag{2001};
    std::vector<color> numbers;
};
// The same tag as the struct above, so that only the tag of the set tells the two apart.
struct holds_a_set_of_colors {
    static constexpr cbor::tag tag{2001};
    std::set<color> numbers;
};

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

#if defined(__STDCPP_FLOAT16_T__)
namespace
{

struct holds_half_precision {
    static constexpr cbor::tag tag{2001};
    std::float16_t one;
    std::vector<std::float16_t> many;
    std::array<std::float16_t, 2> two;
    std::uint8_t after;
    constexpr bool operator==(const holds_half_precision &) const = default;
};

// A std::float16_t is a half-precision number of CBOR: three bytes as a member, two bytes as an element of a
// typed array.
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(
    holds_half_precision{1.5F16, {-0.25F16, 65504.0F16}, {0.0F16, -65504.0F16}, 9}));

}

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
    auto by_path = cbor::schema::at_path<holds_half_precision, "$.two[{}]">(encoded, second, 1);
    CHECK(by_path);
    CHECK(second == 0.0F16);
}
#endif

namespace their
{
// A type of another author: this file does not change it, and names its tag from outside.
struct size {
    std::uint16_t width;
    std::uint16_t height;
    constexpr bool operator==(const size &) const = default;
};
}
template <> inline constexpr cbor::tag cbor::tag_of<their::size>{1703};

namespace
{

struct size_with_a_member_tag {
    static constexpr cbor::tag tag{1703};
    std::uint16_t width;
    std::uint16_t height;
};
#if defined(__cpp_impl_reflection)
struct [[=cbor::tag{1703}]] size_with_an_annotation {
    std::uint16_t width;
    std::uint16_t height;
    constexpr bool operator==(const size_with_an_annotation &) const = default;
};
#endif
struct window {
    static constexpr cbor::tag tag{70001};
    their::size outer;
    std::vector<their::size> panes;
    std::string title;
    cbor::tagged_item<40001, cbor::tagged_item<40000, std::uint16_t>> depth;
    constexpr bool operator==(const window &) const = default;
};

#if !defined(__clang__)
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(window{{640, 480}, {{1, 2}, {3, 4}}, "t", {{8}}}));
#endif

}

// The declaration of cbor::tag gives three ways to name the tag of a struct. Each gives the same bytes, and a
// struct that names its tag in one way reads what a struct of the same shape wrote with another way.
TEST_CASE("each way to name the tag of a struct gives the same bytes")
{
    std::vector<std::byte> from_outside, by_member;
    cbor::schema::encode(from_outside, their::size{640, 480});
    cbor::schema::encode(by_member, size_with_a_member_tag{640, 480});
    CHECK(from_outside == by_member);
    their::size back{};
    auto r = cbor::schema::decode(by_member, back);
    CHECK(r);
    CHECK(back == their::size{640, 480});
#if defined(__cpp_impl_reflection)
    std::vector<std::byte> by_annotation;
    cbor::schema::encode(by_annotation, size_with_an_annotation{640, 480});
    CHECK(by_annotation == from_outside);
    size_with_an_annotation annotated{};
    auto read = cbor::schema::decode(from_outside, annotated);
    CHECK(read);
    CHECK(annotated == size_with_an_annotation{640, 480});
#endif
}

// A struct with a tag from outside stands inside a struct, in a vector, and beside a tagged item around a
// tagged item; a path reaches a member behind the tags.
TEST_CASE("a struct with tagged structs and a tag around a tag comes back, and a path reaches into it")
{
    const window value{{640, 480}, {{1, 2}, {3, 4}}, "title", {{8}}};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    window checked{}, unverified{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, unverified);
    CHECK(first);
    CHECK(second);
    CHECK(checked == value);
    CHECK(unverified == value);
    std::uint16_t height = 0;
    auto by_path = cbor::schema::at_path<window, "$.panes[1].height">(encoded, height);
    CHECK(by_path);
    CHECK(height == 4);
}

// clang ends a constant expression after a fixed count of steps, and the tag of each struct adds steps. So
// g++ proves these three values at compile time, and every compiler runs them here.
TEST_CASE("the values that one compiler does not prove at compile time come back, and every cut fails")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_optionals{7, "ab", point{-1, 2}, 9, {std::int16_t{-3}, std::nullopt}}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_tagged_structs{{-1, 2}, {"n", 3}, {{4, -5}}, 6}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(window{{640, 480}, {{1, 2}, {3, 4}}, "t", {{8}}}));
}

namespace
{

struct motor_of_fixed_size {
    static constexpr cbor::tag tag{1704};
    std::uint32_t cc;
    bool turbo;
    constexpr bool operator==(const motor_of_fixed_size &) const = default;
};
struct car_of_fixed_size {
    static constexpr cbor::tag tag{1703};
    std::uint16_t id;
    motor_of_fixed_size motor;
    std::array<motor_of_fixed_size, 2> spare;
    std::int64_t stamp;
    double price;
    color paint;
    constexpr bool operator==(const car_of_fixed_size &) const = default;
};
constexpr car_of_fixed_size a_car{7, {1600, true}, {{{1, false}, {2, true}}}, -9, 1.5, color::green};

// The declaration of cbor::schema::archived says that its bytes are the data item that encode writes for the
// same T, that get loads one member, that set stores one, and that value gives every member. The compiler
// runs each of them, so none reads or writes outside of the object.
constexpr bool an_archived_struct_holds_the_bytes_of_the_encode_and_gives_each_member()
{
    cbor::schema::archived<car_of_fixed_size> archived{a_car};
    std::vector<std::byte> of_the_struct, of_the_archived;
    cbor::schema::encode(of_the_struct, a_car);
    cbor::schema::encode(of_the_archived, archived);
    if (of_the_struct != of_the_archived || !std::ranges::equal(archived.as_bytes(), of_the_struct))
        return false;
    if (archived.value() != a_car || archived.get<"$">() != a_car)
        return false;
    if (archived.get<"$.id">() != 7 || archived.get<"$.motor">() != motor_of_fixed_size{1600, true} ||
        archived.get<"$.motor.cc">() != 1600 || archived.get<"$.spare[1].turbo">() != true ||
        archived.get<"$.spare[-2].cc">() != 1 || archived.get<"$.stamp">() != -9 || archived.get<"$.price">() != 1.5 ||
        archived.get<"$.paint">() != color::green)
        return false;
    archived.set<"$.motor.cc">(std::uint32_t{2000});
    archived.set<"$.spare[0]">(motor_of_fixed_size{5, true});
    archived.set<"$.stamp">(std::numeric_limits<std::int64_t>::min());
    car_of_fixed_size changed = a_car;
    changed.motor.cc = 2000;
    changed.spare[0] = {5, true};
    changed.stamp = std::numeric_limits<std::int64_t>::min();
    car_of_fixed_size decoded{};
    auto r = cbor::schema::decode(archived.as_bytes(), decoded);
    return r && decoded == changed && archived.value() == changed;
}
static_assert(an_archived_struct_holds_the_bytes_of_the_encode_and_gives_each_member());

// The object holds the bytes of the wire and nothing else: one tag of three bytes and one array head for each
// of the four structs, then the members: a uint16, two times a uint32 and a bool for each of three motors,
// the head of the std::array, an int64, a double and an enumeration of one byte.
static_assert(sizeof(cbor::schema::archived<car_of_fixed_size>) ==
              4 * (size_of_the_tag_head + 1) + 3 + 3 * (5 + 1) + 1 + 9 + 9 + 2);

template <class T, auto Path>
concept gives_the_member_at = requires(const cbor::schema::archived<T> &archived) { archived.template get<Path>(); };
// A path names a member that the struct has; a name that it does not have, an index outside of the
// std::array and a pair of braces do not compile.
static_assert(gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.motor.turbo"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.motor.fuel"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.spare[2]"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.spare[{}]"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.id.more"}>);

template <class T>
concept is_archived = requires { typename cbor::schema::archived<T>; };
// The object has a fixed size, so a struct with a text has no archived form.
static_assert(is_archived<car_of_fixed_size> && !is_archived<two_texts>);

template <class V>
concept is_stored_as_the_cc = requires(cbor::schema::archived<car_of_fixed_size> &archived, const V &member) {
    archived.template set<"$.motor.cc">(member);
};
// set takes the type of the member and no other, so no number changes its type on the way.
static_assert(is_stored_as_the_cc<std::uint32_t> && !is_stored_as_the_cc<int> && !is_stored_as_the_cc<std::uint16_t>);

}

// The declaration of decode into an archived object says that it checks each head, that encoded may be longer
// than the item, and that the destination holds what it held before after an error.
TEST_CASE("decode into an archived struct copies checked bytes and refuses a cut and another type")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_car);
    const std::size_t size_of_the_item = encoded.size();
    encoded.push_back(std::byte{0});
    const car_of_fixed_size before{1, {2, false}, {}, 3, 4.0, color::red};
    cbor::schema::archived<car_of_fixed_size> archived{before};
    auto r = cbor::schema::decode(encoded, archived);
    CHECK(r);
    CHECK(r.offset == size_of_the_item);
    CHECK(archived.value() == a_car);

    for (std::size_t kept = 0; kept < size_of_the_item; ++kept) {
        cbor::schema::archived<car_of_fixed_size> cut{before};
        auto failed = cbor::schema::decode(std::span{encoded}.first(kept), cut);
        CHECK_FALSE(failed);
        CHECK(failed.ec == cbor::errc::unexpected_end);
        CHECK(failed.offset == kept);
        CHECK(cut.value() == before);
    }

    // The bytes of a struct of the same size with a float where the uint32 stands.
    std::vector<std::byte> of_another_type;
    cbor::schema::encode(of_another_type, holds_a_float{1.5F, 7});
    const holds_a_uint32 kept_value{9, 9};
    cbor::schema::archived<holds_a_uint32> refused{kept_value};
    auto wrong = cbor::schema::decode(of_another_type, refused);
    holds_a_uint32 into_the_struct{};
    auto the_same_error = cbor::schema::decode(of_another_type, into_the_struct);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == the_same_error.ec);
    CHECK(wrong.offset == the_same_error.offset);
    CHECK(wrong.ec == cbor::errc::incorrect_type);
    CHECK(refused.get<"$.value">() == 9);
}

// The declaration of archived says that it throws for a date that is no date of the calendar, at the
// construction and at set, and that the object holds what it held before.
TEST_CASE("an archived struct refuses a date that is no date of the calendar")
{
    const std::chrono::year_month_day no_date = std::chrono::year{2001} / std::chrono::February / 30;
    CHECK_THROWS_AS(cbor::schema::archived<holds_a_date>{holds_a_date{no_date}}, std::invalid_argument);
    cbor::schema::archived<holds_a_date> archived{holds_a_date{a_date(2000, 1, 1)}};
    CHECK_THROWS_AS(archived.set<"$.day">(no_date), std::invalid_argument);
    CHECK(archived.get<"$.day">() == a_date(2000, 1, 1));
    archived.set<"$.day">(a_date(1969, 12, 31));
    CHECK(archived.value().day == a_date(1969, 12, 31));
}

namespace
{

// The declaration of cbor::schema::access says that it checks the item as decode does and copies nothing, and
// the declaration of archived_view says that get loads a member from its place. The compiler runs both.
constexpr bool a_view_gives_each_member_of_checked_bytes_where_they_stand()
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_car);
    const std::size_t size_of_the_item = encoded.size();
    encoded.push_back(std::byte{0});
    const auto view = cbor::schema::access<car_of_fixed_size>(encoded);
    if (!view || view->as_bytes().data() != encoded.data() || view->as_bytes().size() != size_of_the_item)
        return false;
    if (view->get<"$.motor.cc">() != 1600 || view->get<"$.spare[1].turbo">() != true || view->get<"$.stamp">() != -9 ||
        view->get<"$.paint">() != color::green || view->value() != a_car)
        return false;
    cbor::schema::archived<car_of_fixed_size> archived{a_car};
    archived.set<"$.id">(std::uint16_t{9});
    const cbor::schema::archived_view<car_of_fixed_size> of_the_archived = archived;
    return of_the_archived.get<"$.id">() == 9 && of_the_archived.as_bytes().data() == archived.as_bytes().data();
}
static_assert(a_view_gives_each_member_of_checked_bytes_where_they_stand());

template <class R>
concept is_accessed = requires(R encoded) { cbor::schema::access<car_of_fixed_size>(std::forward<R>(encoded)); };
// A view of a temporary that owns its bytes would outlive them, so it does not compile; a named buffer and a
// std::span do. A buffer of char is no buffer of std::byte, and the view copies and casts nothing.
static_assert(is_accessed<std::vector<std::byte> &> && is_accessed<const std::vector<std::byte> &> &&
              is_accessed<std::span<const std::byte>>);
static_assert(!is_accessed<std::vector<std::byte>> && !is_accessed<std::vector<char> &>);
static_assert(!std::constructible_from<cbor::schema::archived_view<car_of_fixed_size>,
                                       cbor::schema::archived<car_of_fixed_size>>);
static_assert(!std::default_initializable<cbor::schema::archived_view<car_of_fixed_size>>);

}

// access gives the error that decode gives for the same bytes: the end of the bytes for each cut, and the
// place of the head for another type.
TEST_CASE("access refuses a cut and another type with the error of decode")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_car);
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        const auto cut = cbor::schema::access<car_of_fixed_size>(std::span{encoded}.first(kept));
        REQUIRE_FALSE(cut);
        CHECK(cut.error().ec == cbor::errc::unexpected_end);
        CHECK(cut.error().offset == kept);
    }
    std::vector<std::byte> of_another_type;
    cbor::schema::encode(of_another_type, holds_a_float{1.5F, 7});
    holds_a_uint32 into_the_struct{};
    auto the_same_error = cbor::schema::decode(of_another_type, into_the_struct);
    const auto wrong = cbor::schema::access<holds_a_uint32>(of_another_type);
    REQUIRE_FALSE(wrong);
    CHECK(wrong.error().ec == the_same_error.ec);
    CHECK(wrong.error().offset == the_same_error.offset);
}

