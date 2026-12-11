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
#include <deque>
#include <limits>
#include <list>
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
    std::uint16_t a;
    std::int8_t b;
    bool c;
    constexpr bool operator==(const inner &) const = default;
};

struct outer {
    std::uint32_t id;
    inner in;
    double price;
    std::int64_t big;
    float ratio;
    std::uint8_t small;
    constexpr bool operator==(const outer &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(inner, 2001);
CBOR_DEFINE_TYPE_MEMBERS(outer, 2001);
namespace
{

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
    constexpr bool operator==(const nothing &) const = default;
};

// A head of an array holds its count in one byte up to 23 members and in two bytes from 24, so these two
// structs stand on the two sides of the place where every offset moves by one.
struct with_23 {
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    constexpr bool operator==(const with_23 &) const = default;
};
struct with_24 {
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    bool last;
    constexpr bool operator==(const with_24 &) const = default;
};
struct around_the_border {
    with_23 before;
    with_24 after;
    std::int16_t end;
    constexpr bool operator==(const around_the_border &) const = default;
};

struct holds_a_uint32 {
    std::uint32_t value;
    std::uint8_t after;
};
struct holds_a_float {
    float value;
    std::uint8_t after;
};
struct holds_a_uint8 {
    std::uint8_t value;
};
struct holds_an_int8 {
    std::int8_t value;
};

}
template <class T> struct cbor::describe_members<one_member<T>> {
    static constexpr std::uint64_t tag_number{2001};
};
CBOR_DEFINE_TYPE_MEMBERS(nothing, 2001);
CBOR_DEFINE_TYPE_MEMBERS(with_23, 2001);
CBOR_DEFINE_TYPE_MEMBERS(with_24, 2001);
CBOR_DEFINE_TYPE_MEMBERS(around_the_border, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_uint32, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_float, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_uint8, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_an_int8, 2001);
namespace
{

struct wheel {
    std::uint16_t diameter;
    float air_pressure;
    bool snow_tires;
    constexpr bool operator==(const wheel &) const = default;
};
struct engine {
    std::uint16_t horsepower;
    std::uint32_t cc;
    bool uses_gas;
    constexpr bool operator==(const engine &) const = default;
};
struct car {
    std::string make;
    std::uint8_t seats;
    std::vector<wheel> wheels;
    engine motor;
    std::string model;
    std::int32_t weight;
    constexpr bool operator==(const car &) const = default;
};
struct lot {
    std::uint32_t id;
    std::vector<car> cars;
    std::vector<std::string> notes;
    std::vector<std::uint16_t> numbers;
    bool is_open;
    constexpr bool operator==(const lot &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(wheel, 2001);
CBOR_DEFINE_TYPE_MEMBERS(engine, 2001);
CBOR_DEFINE_TYPE_MEMBERS(car, 2001);
CBOR_DEFINE_TYPE_MEMBERS(lot, 2001);
namespace
{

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
    std::string first;
    std::string second;
    constexpr bool operator==(const two_texts &) const = default;
};
struct holds_numbers {
    std::vector<std::uint16_t> numbers;
    constexpr bool operator==(const holds_numbers &) const = default;
};
struct holds_texts {
    std::uint8_t before;
    std::vector<std::string> texts;
    constexpr bool operator==(const holds_texts &) const = default;
};
struct holds_wheels {
    std::vector<wheel> wheels;
    engine motor;
    constexpr bool operator==(const holds_wheels &) const = default;
};
struct holds_a_struct_with_a_text {
    two_texts texts;
    std::int16_t after;
    constexpr bool operator==(const holds_a_struct_with_a_text &) const = default;
};

// A read of one member gives the value that the full decode gives, for a member at each depth, and it reads
// with no decode of the other members. The compiler runs it, so no read leaves the bytes. The bytes are chars,
// because the compiler makes a std::string_view only from chars.

}
CBOR_DEFINE_TYPE_MEMBERS(two_texts, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_numbers, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_texts, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_wheels, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_struct_with_a_text, 2001);
namespace
{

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
    std::vector<std::byte> value;
};
struct holds_a_text {
    std::string value;
};
struct holds_a_view {
    std::string_view value;
};

// The count of bytes of an item of four more bytes: the head of a text, of an array, and an entry of a table.

}
CBOR_DEFINE_TYPE_MEMBERS(holds_bytes, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_text, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_view, 2001);
namespace
{

constexpr std::size_t size_of_a_count = 5;

}
namespace
{

struct point {
    std::int16_t x;
    std::int16_t y;
    constexpr bool operator==(const point &) const = default;
};
struct holds_fixed_arrays {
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
    std::vector<std::byte> copied;
    std::uint8_t between;
    std::vector<std::byte> empty;
    constexpr bool operator==(const holds_byte_strings &) const = default;
};
struct holds_a_view_of_bytes {
    std::span<const std::byte> viewed;
    std::uint8_t between;
    std::span<const std::byte> empty;
};
struct holds_nested_containers {
    std::array<std::string, 2> names;
    std::vector<std::vector<std::uint16_t>> rows;
    std::vector<std::array<std::uint8_t, 2>> pairs;
    constexpr bool operator==(const holds_nested_containers &) const = default;
};
struct holds_two_texts_in_an_array {
    std::array<std::string, 2> texts;
    constexpr bool operator==(const holds_two_texts_in_an_array &) const = default;
};
struct holds_texts_in_a_vector {
    std::vector<std::string> texts;
};
struct holds_copied_bytes {
    std::vector<std::byte> value;
};
struct holds_byte_strings_of_fixed_size {
    std::array<std::byte, 8> key_identifier;
    std::uint8_t between;
    std::array<std::byte, 64> signature;
    std::array<std::byte, 0> nothing;
    std::array<std::byte, 24> after;
    constexpr bool operator==(const holds_byte_strings_of_fixed_size &) const = default;
};
struct holds_a_key_of_eight_bytes {
    std::array<std::byte, 8> key;
    constexpr bool operator==(const holds_a_key_of_eight_bytes &) const = default;
};
struct holds_a_key_of_nine_bytes {
    std::array<std::byte, 9> key;
    constexpr bool operator==(const holds_a_key_of_nine_bytes &) const = default;
};
struct holds_keys_in_containers {
    std::vector<std::array<std::byte, 4>> keys;
    std::optional<std::array<std::byte, 2>> maybe;
    std::optional<std::array<std::byte, 2>> absent;
    constexpr bool operator==(const holds_keys_in_containers &) const = default;
};
struct holds_keys_in_a_deque {
    std::deque<std::array<std::byte, 4>> keys;
    std::uint8_t after;
    constexpr bool operator==(const holds_keys_in_a_deque &) const = default;
};
struct holds_keys_in_a_list {
    std::list<std::array<std::byte, 4>> keys;
    std::uint8_t after;
    constexpr bool operator==(const holds_keys_in_a_list &) const = default;
};
struct holds_keys_in_an_array {
    std::array<std::array<std::byte, 4>, 3> keys;
    std::uint8_t after;
    constexpr bool operator==(const holds_keys_in_an_array &) const = default;
};
struct holds_keys_in_a_vector {
    std::vector<std::array<std::byte, 4>> keys;
    std::uint8_t after;
    constexpr bool operator==(const holds_keys_in_a_vector &) const = default;
};
struct holds_a_view_of_keys {
    std::span<const std::array<std::byte, 4>> keys;
    std::uint8_t after;
};
struct stamped_key {
    std::uint32_t id;
    std::array<std::byte, 4> key;
    std::int64_t stamp;
    constexpr bool operator==(const stamped_key &) const = default;
};
struct holds_stamped_keys {
    std::vector<stamped_key> keys;
    constexpr bool operator==(const holds_stamped_keys &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(point, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_fixed_arrays, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_byte_strings, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_view_of_bytes, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_nested_containers, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_two_texts_in_an_array, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_texts_in_a_vector, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_copied_bytes, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_byte_strings_of_fixed_size, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_key_of_eight_bytes, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_key_of_nine_bytes, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_keys_in_containers, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_keys_in_a_deque, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_keys_in_a_list, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_keys_in_an_array, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_keys_in_a_vector, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_view_of_keys, 2001);
CBOR_DEFINE_TYPE_MEMBERS(stamped_key, 2002);
CBOR_DEFINE_TYPE_MEMBERS(holds_stamped_keys, 2001);
namespace
{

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
    color paint;
    level height;
    unscoped_with_a_type other;
    std::vector<color> paints;
    constexpr bool operator==(const holds_enumerations &) const = default;
};
struct holds_the_same_integers {
    std::uint8_t paint;
    std::int16_t height;
    std::uint32_t other;
    std::vector<color> paints;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_enumerations, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_the_same_integers, 2001);
namespace
{

template <class E> struct holds_typed_arrays {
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

}
template <class E> struct cbor::describe_members<holds_typed_arrays<E>> {
    static constexpr std::uint64_t tag_number{2001};
};
namespace
{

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
    std::vector<float> values;
    constexpr bool operator==(const holds_floats &) const = default;
};
struct holds_bytes_of_the_same_place {
    std::vector<std::byte> values;
};
struct holds_doubles {
    std::vector<double> values;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_floats, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_bytes_of_the_same_place, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_doubles, 2001);
namespace
{

struct holds_optionals {
    std::optional<std::uint32_t> number;
    std::optional<std::string> text;
    std::optional<point> place;
    std::uint8_t after;
    std::vector<std::optional<std::int16_t>> list;
    constexpr bool operator==(const holds_optionals &) const = default;
};

// A path goes through an optional that holds a value, also where the optional is its last member and the
// value is no optional, and finds nothing behind an optional that is empty.

}
CBOR_DEFINE_TYPE_MEMBERS(holds_optionals, 2001);
namespace
{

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
    std::variant<std::uint8_t, std::string, point, std::monostate> one;
    std::vector<std::variant<bool, double>> many;
    constexpr bool operator==(const holds_variants &) const = default;
};
struct holds_a_variant_of_two {
    std::variant<std::uint8_t, std::string> one;
    std::vector<std::variant<bool, double>> many;
    constexpr bool operator==(const holds_a_variant_of_two &) const = default;
};

struct holds_maps {
    std::map<std::uint16_t, point> fixed;
    std::map<std::string, std::vector<std::string>> dynamic;
    std::unordered_map<std::uint32_t, std::string> hashed;
    std::flat_map<std::int8_t, std::uint8_t> flat;
    bool operator==(const holds_maps &) const = default;
};
struct holds_a_fixed_map {
    std::map<std::uint16_t, std::uint16_t> pairs;
    bool operator==(const holds_a_fixed_map &) const = default;
};
struct holds_a_dynamic_map {
    std::map<std::string, std::uint16_t> pairs;
    bool operator==(const holds_a_dynamic_map &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_variants, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_variant_of_two, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_maps, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_fixed_map, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_dynamic_map, 2001);
namespace
{

struct holds_tuples {
    std::pair<std::uint16_t, std::string> named;
    std::tuple<std::string, std::int8_t, std::vector<std::uint16_t>, std::string, double> mixed;
    std::pair<std::uint8_t, bool> fixed;
    std::tuple<> none;
    std::vector<std::pair<std::string, std::uint8_t>> list;
    constexpr bool operator==(const holds_tuples &) const = default;
};
struct holds_a_pair {
    std::pair<std::uint16_t, std::string> named;
};
struct holds_a_tuple_of_three {
    std::tuple<std::uint16_t, std::string, std::uint8_t> named;
    constexpr bool operator==(const holds_a_tuple_of_three &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_tuples, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_pair, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_tuple_of_three, 2001);
namespace
{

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
    std::tuple<std::vector<std::string>, std::optional<std::string>, std::optional<std::string>,
               std::variant<std::uint8_t, std::string>, std::map<std::string, std::uint8_t>, two_texts,
               std::vector<std::vector<std::uint16_t>>, std::array<std::string, 2>, std::uint16_t>
        all;
    std::uint8_t after;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_a_tuple_with_every_kind, 2001);
namespace
{

struct tagged_point {
    std::int16_t x;
    std::int16_t y;
    constexpr bool operator==(const tagged_point &) const = default;
};
// The head of this tag has five bytes, where the head of the tag above has three.
struct tagged_with_a_text {
    std::string name;
    std::uint8_t after;
    constexpr bool operator==(const tagged_with_a_text &) const = default;
};
struct holds_tagged_structs {
    tagged_point point;
    tagged_with_a_text named;
    std::vector<tagged_point> points;
    std::uint8_t after;
    constexpr bool operator==(const holds_tagged_structs &) const = default;
};
struct holds_tagged_items {
    cbor::tagged_item<std::uint32_t, 1705> number;
    cbor::tagged_item<std::string, 4294967296> text;
    std::uint8_t after;
    constexpr bool operator==(const holds_tagged_items &) const = default;
};
struct holds_another_tagged_item {
    cbor::tagged_item<std::uint32_t, 1707> number;
    cbor::tagged_item<std::string, 4294967296> text;
    std::uint8_t after;
    constexpr bool operator==(const holds_another_tagged_item &) const = default;
};
struct holds_a_time_and_a_date {
    std::chrono::sys_seconds when;
    std::chrono::year_month_day day;
    std::uint8_t after;
    constexpr bool operator==(const holds_a_time_and_a_date &) const = default;
};
struct holds_a_date {
    std::chrono::year_month_day day;
};
struct holds_an_int32 {
    cbor::tagged_item<std::int32_t, 1705> number;
};
struct holds_a_date_and_a_text {
    std::string text;
    std::chrono::year_month_day day;
};

}
CBOR_DEFINE_TYPE_MEMBERS(tagged_point, 1703);
CBOR_DEFINE_TYPE_MEMBERS(tagged_with_a_text, 70000);
CBOR_DEFINE_TYPE_MEMBERS(holds_tagged_structs, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_tagged_items, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_another_tagged_item, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_time_and_a_date, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_date, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_an_int32, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_date_and_a_text, 2001);
namespace
{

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
concept is_taken_as_a_tag = requires { typename cbor::tagged_item<std::uint32_t, Number>; };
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
    std::vector<car> cars;
    std::vector<std::uint16_t> numbers;
    std::array<std::int32_t, 3> three;
    std::array<point, 2> points;
    std::vector<std::vector<std::string>> rows;
    constexpr bool operator==(const holds_containers_for_an_index &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_containers_for_an_index, 2001);
namespace
{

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
    std::set<std::uint16_t> numbers;
    std::set<std::string> texts;
    std::unordered_set<std::int32_t> hashed;
    std::vector<std::set<std::uint8_t>> many;
    std::uint8_t after;
    bool operator==(const holds_sets &) const = default;
};
struct holds_a_set_of_numbers {
    std::set<std::uint16_t> numbers;
    bool operator==(const holds_a_set_of_numbers &) const = default;
};
struct holds_a_set_of_texts {
    std::set<std::string> texts;
    bool operator==(const holds_a_set_of_texts &) const = default;
};
struct holds_an_array_of_items {
    std::vector<color> numbers;
};
// The same tag as the struct above, so that only the tag of the set tells the two apart.
struct holds_a_set_of_colors {
    std::set<color> numbers;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_sets, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_set_of_numbers, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_set_of_texts, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_an_array_of_items, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_set_of_colors, 2001);
#if defined(__STDCPP_FLOAT16_T__)
namespace
{

struct holds_half_precision {
    std::float16_t one;
    std::vector<std::float16_t> many;
    std::array<std::float16_t, 2> two;
    std::uint8_t after;
    constexpr bool operator==(const holds_half_precision &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(holds_half_precision, 2001);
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
CBOR_DEFINE_TYPE_MEMBERS(their::size, 1703);
namespace
{

struct size_with_a_member_tag {
    std::uint16_t width;
    std::uint16_t height;
};
struct window {
    their::size outer;
    std::vector<their::size> panes;
    std::string title;
    cbor::tagged_item<cbor::tagged_item<std::uint16_t, 40000>, 40001> depth;
    constexpr bool operator==(const window &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(size_with_a_member_tag, 1703);
CBOR_DEFINE_TYPE_MEMBERS(window, 70001);

#endif
