// The containers of the standard library: typed arrays of numbers (RFC 8746), arrays, sets and maps. The
// bytes do not say which container wrote them, so each container of a row gives the bytes of the std::vector
// and reads them.
#pragma once
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <version>
#if defined(__cpp_lib_flat_map)
#include <flat_map>
#endif

namespace
{

struct point {
    std::int16_t x;
    std::int16_t y;
    bool operator==(const point &) const = default;
};
struct named {
    std::string name;
    std::uint32_t number;
    bool operator==(const named &) const = default;
};
// Large in memory and short on the wire.
struct record {
    std::uint64_t id = 0;
    std::optional<std::array<std::uint64_t, 64>> spare;
    bool operator==(const record &) const = default;
};
struct three_texts {
    std::string first, second, third;
    bool operator==(const three_texts &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(point, 2101);
CBOR_DEFINE_TYPE(named, 2102);
CBOR_DEFINE_TYPE(record, 2103);
CBOR_DEFINE_TYPE(three_texts, 2104);
namespace
{

using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using texts = std::vector<std::string>;

// The value and the bytes of the same elements in each container. The library reads a std::list where it
// reads a std::deque, so only some rows send a std::list through every way.
template <class E> void each_sequence(const std::vector<E> &value)
{
    const bytes item = every_way_but_replace(value);
    const bytes message = schema_message(value);
    const std::deque<E> deque(value.begin(), value.end());
    CHECK(every_way_but_replace(deque, std::deque<E>(3)) == item);
    CHECK(encoded(std::span<const E>{value}) == item);
    CHECK(schema_message(deque) == message);
    CHECK(schema_message(std::span<const E>{value}) == message);
}

template <class E> void a_list_and_each_sequence(const std::vector<E> &value)
{
    each_sequence(value);
    const std::list<E> list(value.begin(), value.end());
    CHECK(every_way_but_replace(list, std::list<E>(3)) == encoded(value));
    CHECK(schema_message(list) == schema_message(value));
}

template <class M> void a_map_comes_back(const M &value)
{
    every_way_but_replace(value);
    every_way_but_replace(M{});
}

} // namespace
