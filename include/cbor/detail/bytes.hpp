// The bytes of an object under the name of another byte type, and the bytes of a range.
#ifndef CBOR_DETAIL_BYTES_HPP
#define CBOR_DETAIL_BYTES_HPP

#include "tags.hpp"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <ranges>
#include <span>

namespace cbor::detail
{

template <byte B> constexpr std::uint8_t to_uint8(B from) noexcept
{
    return static_cast<std::uint8_t>(from);
}

#if defined(__clang__)
#pragma clang unsafe_buffer_usage begin
#endif
template <byte To, class From>
    requires byte<From> || std::same_as<From, char8_t>
constexpr std::span<const To> view_as(std::span<const From> bytes) noexcept
{
    if constexpr (std::same_as<To, From>)
        return bytes;
    else
        return std::span<const To>{reinterpret_cast<const To *>(bytes.data()), bytes.size()};
}
#if defined(__clang__)
#pragma clang unsafe_buffer_usage end
#endif

template <class To> struct cast_to_fn {
    template <class From> constexpr To operator()(From from) const noexcept { return static_cast<To>(from); }
};
template <class To> inline constexpr cast_to_fn<To> cast_to{};

template <byte To, byte From> constexpr void copy_as(std::span<const From> from, std::span<To> to) noexcept
{
    if consteval {
        std::ranges::transform(from, to.begin(), cast_to<To>);
    } else {
        std::ranges::copy(view_as<To>(from), to.begin());
    }
}

template <range_of_bytes R>
constexpr std::span<const std::ranges::range_value_t<R>> bytes_of(const R &encoded) noexcept
{
    return std::span<const std::ranges::range_value_t<R>>{encoded};
}

inline bool the_two_overlap(std::span<const char> a, std::span<const char> b) noexcept
{
    const std::less<const char *> stands_before;
    return !a.empty() && stands_before(std::to_address(a.begin()), std::to_address(b.end())) &&
           stands_before(std::to_address(b.begin()), std::to_address(a.end()));
}

} // namespace cbor::detail

#endif
