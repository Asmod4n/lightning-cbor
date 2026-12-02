// The cursor over encoded bytes and the read of the head of a data item (RFC 8949, section 3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_CORE_HPP
#define CBOR_CORE_HPP

#include "error.hpp"
#include "rfc8949.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <utility>

namespace cbor
{

template <class B>
concept byte = std::same_as<B, std::byte> || std::same_as<B, unsigned char> || std::same_as<B, char>;

namespace detail
{

using rfc8949::major_type;

template <class T>
concept unsigned_integer =
    std::unsigned_integral<T> && !std::same_as<T, bool> && !std::same_as<T, char> &&
    !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> &&
    !std::same_as<T, char32_t>;

class cursor;

struct front_and_rest;

class cursor
{
    std::span<const std::byte> bytes;
    constexpr explicit cursor(std::span<const std::byte> rest) noexcept : bytes{rest} {}
    friend constexpr cursor start_at(std::span<const std::byte> encoded) noexcept;
    friend constexpr front_and_rest split_at(cursor at, std::size_t count) noexcept;

  public:
    constexpr cursor() noexcept = default;
    cursor(const cursor &) = delete;
    cursor &operator=(const cursor &) = delete;
    constexpr cursor(cursor &&) noexcept = default;
    constexpr cursor &operator=(cursor &&) noexcept = default;
    constexpr explicit operator bool() const noexcept { return bytes.data() != nullptr; }
    constexpr std::size_t remaining() const noexcept { return bytes.size(); }
};

struct front_and_rest {
    std::span<const std::byte> front;
    cursor rest;
};

constexpr cursor start_at(std::span<const std::byte> encoded) noexcept
{
    return cursor{encoded};
}

constexpr front_and_rest split_at(cursor at, std::size_t count) noexcept
{
    if (count > at.bytes.size() || !at) [[unlikely]]
        return {};
    return {at.bytes.first(count), cursor{at.bytes.subspan(count)}};
}

constexpr std::size_t count_of_following_bytes(std::uint8_t additional_information) noexcept
{
    return std::size_t{1} << (additional_information - rfc8949::least_information_with_following_bytes);
}

constexpr cursor read_head(cursor at, major_type expected, std::uint64_t &argument) noexcept
{
    front_and_rest initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest) [[unlikely]]
        return {};
    const auto initial_byte = std::to_integer<std::uint8_t>(initial.front.front());
    if (major_type{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)} !=
        expected) [[unlikely]]
        return {};
    const auto information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    if (information < rfc8949::least_information_with_following_bytes) {
        argument = information;
        return std::move(initial.rest);
    }
    if (information > rfc8949::greatest_information_with_following_bytes) [[unlikely]]
        return {};
    front_and_rest following = split_at(std::move(initial.rest), count_of_following_bytes(information));
    if (!following.rest) [[unlikely]]
        return {};
    std::uint64_t in_network_byte_order = 0;
    for (const std::byte next : following.front)
        in_network_byte_order =
            (in_network_byte_order << rfc8949::bits_of_a_byte) | std::to_integer<std::uint64_t>(next);
    argument = in_network_byte_order;
    return std::move(following.rest);
}

template <unsigned_integer T> constexpr cursor read(cursor at, T &value) noexcept
{
    std::uint64_t argument = 0;
    cursor next = read_head(std::move(at), major_type::unsigned_integer, argument);
    if (!next || !std::in_range<T>(argument)) [[unlikely]]
        return {};
    value = static_cast<T>(argument);
    return next;
}

[[gnu::cold]] constexpr decode_result find_the_error_of_a_head(std::span<const std::byte> encoded,
                                                               major_type expected,
                                                               std::uint64_t greatest_argument) noexcept
{
    if (encoded.empty())
        return {encoded.size(), errc::unexpected_end};
    const std::size_t place_of_the_head = 0;
    const auto initial_byte = std::to_integer<std::uint8_t>(encoded.front());
    const major_type found{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    const auto information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    const bool has_a_length = found == major_type::byte_string || found == major_type::text_string ||
                              found == major_type::array || found == major_type::map;
    if (information == rfc8949::information_of_indefinite_length && has_a_length)
        return {place_of_the_head, errc::indefinite_length};
    if (information > rfc8949::greatest_information_with_following_bytes)
        return {place_of_the_head, errc::not_well_formed};
    if (found != expected)
        return {place_of_the_head, errc::wrong_major_type};
    std::uint64_t argument = 0;
    if (!read_head(start_at(encoded), expected, argument))
        return {encoded.size(), errc::unexpected_end};
    if (argument > greatest_argument)
        return {place_of_the_head, errc::value_out_of_range};
    return {place_of_the_head, errc::not_well_formed};
}

template <unsigned_integer T>
constexpr std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)>
head_in_native_width(major_type major, T argument) noexcept
{
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> head{};
    const auto information = static_cast<unsigned>(rfc8949::least_information_with_following_bytes) +
                             static_cast<unsigned>(std::countr_zero(sizeof(T)));
    head.front() = static_cast<std::byte>(
        (static_cast<unsigned>(std::to_underlying(major)) << rfc8949::bits_of_additional_information) | information);
    std::uint64_t rest = argument;
    for (std::byte &place : head | std::views::drop(rfc8949::size_of_initial_byte) | std::views::reverse) {
        place = static_cast<std::byte>(rest & rfc8949::mask_of_a_byte);
        rest >>= rfc8949::bits_of_a_byte;
    }
    return head;
}

template <std::ranges::contiguous_range R>
    requires byte<std::ranges::range_value_t<R>>
constexpr std::span<const std::byte> bytes_of(const R &encoded) noexcept
{
    if constexpr (std::same_as<std::ranges::range_value_t<R>, std::byte>)
        return std::span<const std::byte>{encoded};
    else
        return std::as_bytes(std::span{encoded});
}

}
}

#endif
