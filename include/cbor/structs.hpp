// cbor::structs: a CBOR data item becomes a C++ value, and a C++ value becomes a CBOR data item (RFC 8949).
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_STRUCTS_HPP
#define CBOR_STRUCTS_HPP

#include "core.hpp"

#include <limits>
#include <vector>

namespace cbor::structs
{

/// Reads the first data item of `encoded` into `value`. After an error, `value` holds `T{}`.
template <std::ranges::contiguous_range R, detail::unsigned_integer T>
    requires byte<std::ranges::range_value_t<R>>
constexpr decode_result decode(const R &encoded, T &value) noexcept
{
    const std::span<const std::byte> bytes = detail::bytes_of(encoded);
    const detail::cursor end = detail::read(detail::start_at(bytes), value);
    if (!end) [[unlikely]] {
        value = T{};
        return detail::find_the_error_of_a_head(bytes, detail::major_type::unsigned_integer,
                                                std::numeric_limits<T>::max());
    }
    return {bytes.size() - end.remaining(), errc{}};
}

/// Writes `value` to the start of `destination` as one data item, in the width of its type.
template <byte B, std::size_t N, detail::unsigned_integer T>
constexpr encode_result encode(std::span<B, N> destination, T value) noexcept
{
    const auto head = detail::head_in_native_width(detail::major_type::unsigned_integer, value);
    if (destination.size() < head.size()) [[unlikely]]
        return {0, errc::output_too_small};
    std::ranges::transform(head, destination.begin(), [](std::byte from) { return static_cast<B>(from); });
    return {head.size(), errc{}};
}

/// Appends `value` to `destination` as one data item, in the width of its type.
template <byte B, class A, detail::unsigned_integer T>
constexpr void encode(std::vector<B, A> &destination, T value)
{
    const auto head = detail::head_in_native_width(detail::major_type::unsigned_integer, value);
    destination.append_range(head | std::views::transform([](std::byte from) { return static_cast<B>(from); }));
}

}

#endif
