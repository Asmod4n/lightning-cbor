// cbor::schema writes a struct as an array with heads of a fixed width. The members of a fixed size stand
// first, then an entry of five bytes for each other member with the place where it starts, and then these
// members. The tables of the other test files send each type through cbor::schema too; this file holds what
// only a struct of cbor::schema has.
#pragma once
#include "ways.hpp"

#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif

namespace
{

struct nothing {
    bool operator==(const nothing &) const = default;
};
// The head of an array has one byte up to 23 members and two bytes from 24.
struct with_23 {
    std::uint8_t a = 1, b = 2, c = 3, d = 4, e = 5, f = 6, g = 7, h = 8, i = 9, j = 10, k = 11, l = 12,
                 m = 13, n = 14, o = 15, p = 16, q = 17, r = 18, s = 19, t = 20, u = 21, v = 22, w = 23;
    bool operator==(const with_23 &) const = default;
};
struct with_24 {
    std::uint8_t a = 1, b = 2, c = 3, d = 4, e = 5, f = 6, g = 7, h = 8, i = 9, j = 10, k = 11, l = 12,
                 m = 13, n = 14, o = 15, p = 16, q = 17, r = 18, s = 19, t = 20, u = 21, v = 22, w = 23;
    bool x = true;
    bool operator==(const with_24 &) const = default;
};
struct nested {
    with_23 before;
    with_24 after;
    std::int16_t end;
    bool operator==(const nested &) const = default;
};
struct two_texts {
    std::string first, second;
    bool operator==(const two_texts &) const = default;
};
struct one_text {
    std::string first;
    bool operator==(const one_text &) const = default;
};
struct with_a_large_array {
    std::uint32_t id = 0;
    std::array<std::byte, 40000> data{};
    std::uint16_t end = 0;
    bool operator==(const with_a_large_array &) const = default;
};
// Members of every size in an order that is not the order of the wire.
struct mixed {
    std::string name;
    std::uint16_t number;
    std::vector<two_texts> texts;
    nested inside;
    std::optional<two_texts> maybe;
    double last;
    bool operator==(const mixed &) const = default;
};

template <class Number> struct before_a_number {
    std::uint8_t before;
    Number number;
    bool operator==(const before_a_number &) const = default;
};
template <class Number> struct text_before_a_number {
    std::string text;
    Number number;
    bool operator==(const text_before_a_number &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(nothing, 2201);
CBOR_DEFINE_TYPE(with_23, 2202);
CBOR_DEFINE_TYPE(with_24, 2203);
CBOR_DEFINE_TYPE(nested, 2204);
CBOR_DEFINE_TYPE(two_texts, 2205);
CBOR_DEFINE_TYPE(one_text, 2205);
CBOR_DEFINE_TYPE(mixed, 2206);
CBOR_DEFINE_TYPE(with_a_large_array, 2207);
template <class Number> struct cbor::describe_members<before_a_number<Number>> {
    static constexpr std::uint64_t tag{2207};
};
template <class Number> struct cbor::describe_members<text_before_a_number<Number>> {
    static constexpr std::uint64_t tag{2208};
};
namespace
{

using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::every_way;
using ways::every_way_but_replace;
using ways::schema_message;
using ways::schema_refuses;
constexpr std::size_t size_of_a_tag = 3;
constexpr std::size_t size_of_an_entry = 5;

} // namespace
