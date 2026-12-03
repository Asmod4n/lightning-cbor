// The structs, the values and the helpers of the tests of cbor::schema. Each test file of cbor::schema includes
// this file, so that the files compile at the same time.
#ifndef CBOR_TEST_SCHEMA_TYPES_HPP
#define CBOR_TEST_SCHEMA_TYPES_HPP

#include <cbor/path.hpp>
#include <cbor/schema.hpp>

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

// A cbor::tagged_item takes no number that a type of the standard library owns in this library, none of the
// tags of shared values, not tag 55799 and none of the numbers that the registry of IANA calls always
// invalid. The list is written from the registry (iana.org/assignments/cbor-tags) and from RFC 8746.
template <std::uint64_t Number>
concept is_taken_as_a_tag = requires { typename cbor::tagged_item<Number, std::uint32_t>; };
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
template <class Root, class Index> concept takes_one_index = requires(const std::vector<std::byte> &encoded, std::uint16_t &value, Index index) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value, index);
};
template <class Root> concept takes_no_index = requires(const std::vector<std::byte> &encoded, std::uint16_t &value) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value);
};
template <class Root> concept takes_two_indices = requires(const std::vector<std::byte> &encoded, std::uint16_t &value) {
    cbor::schema::at_path<Root, "$.numbers[{}]">(encoded, value, 1, 2);
};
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
struct window {
    static constexpr cbor::tag tag{70001};
    their::size outer;
    std::vector<their::size> panes;
    std::string title;
    cbor::tagged_item<40001, cbor::tagged_item<40000, std::uint16_t>> depth;
    constexpr bool operator==(const window &) const = default;
};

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
template <class T, auto Path>
concept gives_the_member_at = requires(const cbor::schema::archived<T> &archived) { archived.template get<Path>(); };
template <class T>
concept is_archived = requires { typename cbor::schema::archived<T>; };
template <class V>
concept is_stored_as_the_cc = requires(cbor::schema::archived<car_of_fixed_size> &archived, const V &member) {
    archived.template set<"$.motor.cc">(member);
};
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
template <class R>
concept is_accessed = requires(R encoded) { cbor::schema::access<car_of_fixed_size>(std::forward<R>(encoded)); };
}

#endif
