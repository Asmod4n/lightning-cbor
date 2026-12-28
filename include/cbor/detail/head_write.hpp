// The write of the head of a data item (RFC 8949, sections 3 and 4.1).
// https://www.rfc-editor.org/rfc/rfc8949#section-4.1
#ifndef CBOR_DETAIL_HEAD_WRITE_HPP
#define CBOR_DETAIL_HEAD_WRITE_HPP

#include "head.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <type_traits>

namespace cbor::detail
{

template <unsigned_integer T>
constexpr std::byte initial_byte_before_the_native_width(major_type major) noexcept
{
    const auto information =
        unsigned{rfc8949::least_information_with_following_bytes} + unsigned{std::countr_zero(sizeof(T))};
    return static_cast<std::byte>(initial_byte_of(major, information));
}

template <unsigned_integer T>
constexpr std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)>
head_in_native_width(major_type major, T argument) noexcept
{
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> head{};
    head.front() = initial_byte_before_the_native_width<T>(major);
    std::uint64_t rest = argument;
    for (std::byte &place : head | std::views::drop(rfc8949::size_of_initial_byte) | std::views::reverse) {
        place = static_cast<std::byte>(rest & rfc8949::mask_of_a_byte);
        rest >>= rfc8949::bits_of_a_byte;
    }
    return head;
}

struct shortest_head {
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(std::uint64_t)> bytes;
    std::size_t size;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{bytes}.first(size); }
};

CBOR_ALWAYS_INLINE constexpr shortest_head head_in_shortest_form(major_type major,
                                                                 std::uint64_t argument) noexcept
{
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    const auto bits = static_cast<unsigned>(std::bit_width(argument));
    const unsigned doublings = unsigned{bits > std::numeric_limits<std::uint8_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint16_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint32_t>::digits};
    const bool stands_in_the_initial_byte = argument < rfc8949::least_information_with_following_bytes;
    const unsigned information = stands_in_the_initial_byte
                                     ? static_cast<unsigned>(argument)
                                     : rfc8949::least_information_with_following_bytes + doublings;
    const std::uint64_t first_at_the_top = argument
                                           << (bits_of_the_argument - (rfc8949::bits_of_a_byte << doublings));
    shortest_head head{};
    head.bytes.front() = static_cast<std::byte>(initial_byte_of(major, information));
    std::ranges::copy(
        std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            std::endian::native == std::endian::little ? std::byteswap(first_at_the_top) : first_at_the_top),
        std::span{head.bytes}.subspan(rfc8949::size_of_initial_byte).begin());
    head.size =
        rfc8949::size_of_initial_byte + (stands_in_the_initial_byte ? 0U : std::size_t{1} << doublings);
    return head;
}

template <class S> constexpr void append_the_tag(S &sink, tag_of_the_type tag)
{
    if (tag.requirement != tag_requirement::not_a_tag)
        sink.put(head_in_shortest_form(major_type::tag, tag.number).used());
}

struct head_in_two_words {
    std::uint64_t first_eight_bytes_as_they_stand_in_memory;
    std::byte ninth_byte;
    std::size_t size;
    constexpr std::array<std::byte, sizeof(std::uint64_t)> first_eight_bytes() const noexcept
    {
        return std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            first_eight_bytes_as_they_stand_in_memory);
    }
    constexpr operator shortest_head() const noexcept
    {
        shortest_head head{};
        std::ranges::copy(first_eight_bytes(), head.bytes.begin());
        head.bytes.back() = ninth_byte;
        head.size = size;
        return head;
    }
};

CBOR_ALWAYS_INLINE constexpr head_in_two_words head_as_two_words(major_type major,
                                                                 std::uint64_t argument) noexcept
{
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    const auto bits = static_cast<unsigned>(std::bit_width(argument));
    const unsigned doublings = unsigned{bits > std::numeric_limits<std::uint8_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint16_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint32_t>::digits};
    const bool stands_in_the_initial_byte = argument < rfc8949::least_information_with_following_bytes;
    const unsigned information = stands_in_the_initial_byte
                                     ? static_cast<unsigned>(argument)
                                     : rfc8949::least_information_with_following_bytes + doublings;
    const std::uint64_t initial_byte = initial_byte_of(major, information);
    const std::uint64_t first_at_the_top = argument
                                           << (bits_of_the_argument - (rfc8949::bits_of_a_byte << doublings));
    const std::uint64_t argument_in_the_order_of_the_wire = std::byteswap(first_at_the_top);
    return {std::endian::native == std::endian::little
                ? (argument_in_the_order_of_the_wire << rfc8949::bits_of_a_byte) | initial_byte
                : (initial_byte << (bits_of_the_argument - rfc8949::bits_of_a_byte)) |
                      (first_at_the_top >> rfc8949::bits_of_a_byte),
            static_cast<std::byte>(first_at_the_top & std::numeric_limits<std::uint8_t>::max()),
            rfc8949::size_of_initial_byte + (stands_in_the_initial_byte ? 0U : std::size_t{1} << doublings)};
}

template <unsigned_integer T> constexpr auto data_item_of(T value) noexcept
{
    return head_in_native_width(major_type::unsigned_integer, value);
}

template <unsigned_integer T>
constexpr void
put_the_head_in_native_width(std::span<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> to,
                             major_type major, T argument) noexcept
{
    if consteval {
        std::ranges::copy(head_in_native_width(major, argument), to.begin());
    } else {
        to.front() = initial_byte_before_the_native_width<T>(major);
        std::ranges::copy(
            std::bit_cast<std::array<std::byte, sizeof(T)>>(
                std::endian::native == std::endian::little ? std::byteswap(argument) : argument),
            to.template subspan<rfc8949::size_of_initial_byte>().begin());
    }
}

template <signed_integer T> constexpr auto data_item_of(T value) noexcept
{
    using argument = std::make_unsigned_t<T>;
    return value < 0 ? head_in_native_width(major_type::negative_integer,
                                            static_cast<argument>(~static_cast<std::uint64_t>(value)))
                     : head_in_native_width(major_type::unsigned_integer, static_cast<argument>(value));
}

constexpr std::array<std::byte, rfc8949::size_of_initial_byte>
initial_byte_of_a_simple_value(std::uint8_t information) noexcept
{
    return {static_cast<std::byte>(initial_byte_of(major_type::simple_or_float, information))};
}

template <boolean T> constexpr auto data_item_of(T value) noexcept
{
    return initial_byte_of_a_simple_value(value ? rfc8949::information_of_true
                                                : rfc8949::information_of_false);
}

template <null T> constexpr auto data_item_of(T) noexcept
{
    return initial_byte_of_a_simple_value(rfc8949::information_of_null);
}

template <undefined T> constexpr auto data_item_of(T) noexcept
{
    return initial_byte_of_a_simple_value(rfc8949::information_of_undefined);
}

constexpr auto data_item_of(float value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint32_t>(value));
}

constexpr auto data_item_of(double value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint64_t>(value));
}

} // namespace cbor::detail

#endif
