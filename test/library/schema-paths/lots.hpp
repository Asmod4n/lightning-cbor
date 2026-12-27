// A path of cbor::schema goes to its member by the places in the message: at_path reads it, a wildcard and a
// slice walk over the elements, and replace_at_path writes a member of a fixed size.
#pragma once
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace
{

struct engine {
    std::uint32_t cc;
    bool turbo;
    bool operator==(const engine &) const = default;
};
struct car {
    std::string make;
    std::vector<engine> engines;
    std::vector<std::uint16_t> sizes;
    std::optional<std::uint8_t> seats;
    std::uint32_t weight;
    bool operator==(const car &) const = default;
};
struct lot {
    std::uint16_t id;
    std::vector<car> cars;
    std::array<std::uint8_t, 3> ids;
    std::array<engine, 2> spare;
    std::optional<std::array<std::uint32_t, 3>> numbers;
    std::optional<std::array<engine, 2>> two;
    std::deque<std::string> names;
    std::list<std::int16_t> list;
    bool operator==(const lot &) const = default;
};
// A struct of a fixed size with each kind of member that replace_at_path writes.
struct fixed_car {
    std::uint16_t id;
    std::int64_t stamp;
    engine motor;
    std::array<engine, 2> spare;
    std::chrono::year_month_day sold;
    bool operator==(const fixed_car &) const = default;
};
struct other_engine {
    float cc;
    bool turbo;
};

// A walk fills this struct in one piece where the compiler has reflection and the function takes it as a
// value.
enum class kind : std::uint16_t { plain = 1, other = 65535 };
struct reading {
    std::uint8_t a;
    std::int8_t b;
    std::uint16_t c;
    std::int16_t d;
    std::uint32_t e;
    std::int32_t f;
    std::uint64_t g;
    std::int64_t h;
    float i;
    double j;
    bool k;
    kind l;
    bool m;
    bool operator==(const reading &) const = default;
};
// Three structs beside that case: a small one, one with a text, and one of exactly 64 bytes.
struct small {
    std::uint64_t a;
    std::int32_t b;
    double c;
    bool operator==(const small &) const = default;
};
struct named {
    std::string name;
    std::uint64_t a, b, c, d;
    bool operator==(const named &) const = default;
};
struct of_eight_words {
    std::uint64_t a;
    std::int64_t b;
    double c;
    std::uint32_t d;
    std::int16_t e;
    bool f;
    std::uint64_t g, h, i, j;
    bool operator==(const of_eight_words &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(engine, 2301);
CBOR_DEFINE_TYPE(car, 2302);
CBOR_DEFINE_TYPE(lot, 2303);
CBOR_DEFINE_TYPE(fixed_car, 2304);
CBOR_DEFINE_TYPE(other_engine, 2301);
CBOR_DEFINE_TYPE(reading, 2305);
CBOR_DEFINE_TYPE(small, 2306);
CBOR_DEFINE_TYPE(named, 2307);
CBOR_DEFINE_TYPE(of_eight_words, 2308);
namespace
{

using cbor::errc;
using cbor::schema::at_path;
using cbor::schema::replace_at_path;
using cbor::schema::unverified_at_path;
using ways::bytes;
using ways::changed;
using ways::encoded_by_schema;
using ways::schema_item;
using ways::the_first;
constexpr std::size_t size_of_a_tag = 3;
constexpr std::size_t size_of_an_entry = 5;

inline lot a_lot()
{
    return {515,
            {{"alpha", {{16, false}, {17, true}}, {1, 2, 3}, 4, 1100},
             {"be", {}, {}, std::nullopt, 2200},
             {"gamma, the long one", {{18, false}}, {9}, 5, 3300},
             {"d", {{19, true}, {20, true}, {21, false}}, {7, 8}, std::nullopt, 4400}},
            {7, 8, 9},
            {{{14, true}, {15, false}}},
            {{7, 8, 9}},
            {{{{1, true}, {2, false}}}},
            {"first name", "", "third"},
            {-1, 2, 300}};
}

// The path reads the value in both modes, and the bytes of the value stand at the place of the result. A cut
// gives the whole value, or it is the end of the bytes and the value is empty.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives(const bytes &message, const T &value, const bytes &item, Index... index)
{
    T read{}, trusted{};
    const auto r = at_path<path, Root>(message, read, index...);
    const auto u = unverified_at_path<path, Root>(message, trusted, index...);
    if (!r || !u || read != value || trusted != value || r.offset != u.offset ||
        !std::ranges::equal(std::span{message}.subspan(r.offset, item.size()), item))
        return false;
    for (std::size_t count = 0; count < message.size(); ++count) {
        const bytes cut = the_first(count, message);
        read = trusted = value;
        const auto of_the_cut = at_path<path, Root>(cut, read, index...);
        const auto without_a_check = unverified_at_path<path, Root>(cut, trusted, index...);
        if (of_the_cut.ec != without_a_check.ec || read != trusted)
            return false;
        if (of_the_cut ? count < r.offset + item.size() || read != value
                       : of_the_cut.ec != errc::unexpected_end || read != T{})
            return false;
    }
    return true;
}
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives_the_member(const bytes &message, const T &value, Index... index)
{
    return gives<path, Root>(message, value, schema_item(value), index...);
}
// An element of a typed array has no head.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives_the_element(const bytes &message, const T &value, Index... index)
{
    const auto little_endian = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    return gives<path, Root>(message, value, bytes(little_endian.begin(), little_endian.end()), index...);
}

// The place and the code of the checked read. The unverified read gives `of_unverified`, and errc{} says that
// it reads.
template <cbor::path_expression path, class Root, class T, class... Index>
bool fails(const bytes &message, const T &before, errc code, std::size_t place, errc of_unverified,
           Index... index)
{
    T read = before, trusted = before;
    const auto r = at_path<path, Root>(message, read, index...);
    const auto u = unverified_at_path<path, Root>(message, trusted, index...);
    return r.ec == code && r.offset == place && read == T{} && u.ec == of_unverified && (u || trusted == T{});
}
template <cbor::path_expression path, class Root, class T, class... Index>
bool finds_nothing(const bytes &message, const T &before, Index... index)
{
    T read = before, trusted = before;
    return at_path<path, Root>(message, read, index...).ec == errc::path_not_found && read == T{} &&
           unverified_at_path<path, Root>(message, trusted, index...).ec == errc::path_not_found &&
           trusted == T{};
}
template <cbor::path_expression path, class Root, class T> std::size_t place_of(const bytes &message)
{
    T read{};
    const auto r = at_path<path, Root>(message, read);
    REQUIRE(r);
    return r.offset;
}

// What a walk gave: the error, its place and the bytes of each item, so that a NaN is equal to itself.
struct calls_of_a_walk {
    errc ec{};
    std::size_t place = 0;
    std::vector<bytes> items;
    bool operator==(const calls_of_a_walk &) const = default;
};
template <cbor::path_expression path, class Root, class Parameter, class... Index>
constexpr calls_of_a_walk walk(bool is_checked, const bytes &message, Index... index)
{
    calls_of_a_walk calls;
    const auto each = [&](Parameter item) { calls.items.push_back(ways::encoded(item)); };
    const auto r = is_checked ? at_path<path, Root>(message, each, index...)
                              : unverified_at_path<path, Root>(message, each, index...);
    calls.ec = r.ec;
    calls.place = r.offset;
    return calls;
}
// Both modes give each value in the order of the message, to a function that takes a value and to one that
// takes a reference. A cut gives the first of the values and the end of the bytes.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool walks(const bytes &message, std::size_t place, const std::vector<T> &values, Index... index)
{
    calls_of_a_walk expected{errc{}, place, {}};
    for (const T &value : values)
        expected.items.push_back(ways::encoded(value));
    for (const bool is_checked : {true, false}) {
        if (walk<path, Root, T>(is_checked, message, index...) != expected ||
            walk<path, Root, const T &>(is_checked, message, index...) != expected)
            return false;
        for (std::size_t count = 1; count < message.size(); ++count) {
            const calls_of_a_walk of_the_cut =
                walk<path, Root, T>(is_checked, the_first(count, message), index...);
            if (of_the_cut.ec == errc{} ? of_the_cut != expected
                                        : of_the_cut.ec != errc::unexpected_end ||
                                              std::ranges::mismatch(expected.items, of_the_cut.items).in2 !=
                                                  of_the_cut.items.end())
                return false;
        }
    }
    return true;
}
template <class T> using holder = ways::holds_before_a_text<std::vector<T>>;

} // namespace
