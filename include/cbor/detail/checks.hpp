// The checks of sizes and counts, each one once, and the errors of a wrong use.
#ifndef CBOR_DETAIL_CHECKS_HPP
#define CBOR_DETAIL_CHECKS_HPP

#include "macros.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <ranges>
#include <span>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
{

[[noreturn]] inline void throw_invalid_argument(const char *what)
{
#if defined(__cpp_exceptions)
    throw std::invalid_argument{what};
#else
    std::ignore = what;
    std::terminate();
#endif
}

[[noreturn]] inline void throw_length_error(const char *what)
{
#if defined(__cpp_exceptions)
    throw std::length_error{what};
#else
    std::ignore = what;
    std::terminate();
#endif
}

inline constexpr const char *text_is_not_utf8 = "cbor: a text or a character is not UTF-8";
inline constexpr const char *variant_holds_no_value = "cbor: a std::variant holds no value";
inline constexpr const char *item_is_not_well_formed =
    "cbor: a cbor::data_item is empty, or its bytes changed and are no longer one well-formed item";
inline constexpr const char *message_is_too_large =
    "cbor: the message holds more bytes than a std::uint32_t counts";

#if defined(__cpp_lib_saturation_arithmetic) && __cpp_lib_saturation_arithmetic >= 202603L
using std::saturating_add;
using std::saturating_cast;
using std::saturating_mul;
#else
template <std::unsigned_integral T> constexpr T saturating_add(T x, T y) noexcept
{
    T sum{};
    return __builtin_add_overflow(x, y, &sum) ? std::numeric_limits<T>::max() : sum;
}
template <std::unsigned_integral T> constexpr T saturating_mul(T x, T y) noexcept
{
    T product{};
    return __builtin_mul_overflow(x, y, &product) ? std::numeric_limits<T>::max() : product;
}
template <std::unsigned_integral To, std::unsigned_integral From>
constexpr To saturating_cast(From x) noexcept
{
    return std::in_range<To>(x) ? static_cast<To>(x) : std::numeric_limits<To>::max();
}
#endif

template <std::ranges::input_range R> constexpr bool each_stands_once(const R &values)
{
    std::vector<std::ranges::range_value_t<R>> sorted(std::from_range, values);
    std::ranges::sort(sorted);
    return std::ranges::adjacent_find(sorted) == sorted.end();
}

constexpr bool the_count_is_more_than_the_bytes_hold(std::uint64_t count, std::uint64_t least_bytes_of_one,
                                                     std::size_t bytes_left) noexcept
{
    return saturating_mul(count, least_bytes_of_one) > bytes_left;
}
inline bool the_two_overlap(std::span<const char> a, std::span<const char> b) noexcept
{
    const std::less<const char *> stands_before;
    return !a.empty() && stands_before(std::to_address(a.begin()), std::to_address(b.end())) &&
           stands_before(std::to_address(b.begin()), std::to_address(a.end()));
}
constexpr bool the_room_is_less_than(std::size_t count, std::size_t capacity, std::size_t used) noexcept
{
    return capacity - used < count;
}

} // namespace cbor::detail

#endif
