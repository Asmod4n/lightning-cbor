#pragma once
#include "times.hpp"

namespace
{

constexpr std::int8_t base = 1;
constexpr std::int8_t milli = -3;
constexpr std::int8_t micro = -6;
constexpr std::int8_t nano = -9;
constexpr std::int8_t atto = -18;

bytes pair(const auto &key, const auto &value)
{
    return joined(encoded(key), encoded(value));
}

// The tag head of T has three bytes. Behind it stands a map of the pairs, each as pair() gives it.
constexpr std::size_t place_of_the_map = 3;
template <class T> bytes extended(const std::vector<bytes> &pairs)
{
    std::map<std::uint8_t, bool> of_that_count;
    for (std::uint8_t i = 0; i < pairs.size(); ++i)
        of_that_count.emplace(i, true);
    bytes item =
        joined(ways::the_first(place_of_the_map, encoded(T{})), ways::the_first(1, encoded(of_that_count)));
    for (const bytes &one : pairs)
        item = joined(item, one);
    return item;
}

using fine = sys_time<nanoseconds>;
using coarse = sys_time<milliseconds>;

} // namespace
