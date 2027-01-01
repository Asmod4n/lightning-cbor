// The read and the write of a text string and of a character of UTF-8 (RFC 3629).
// https://www.rfc-editor.org/rfc/rfc3629
#ifndef CBOR_DETAIL_UTF8_HPP
#define CBOR_DETAIL_UTF8_HPP

#include "head_write.hpp"
#include "read.hpp"
#include "rfc3629.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

#if defined(CBOR_CHECKS_UTF8)
#include <simdutf.h>
#elif defined(CBOR_HARDENED) && (!defined(__GLIBCXX__) || defined(__OPTIMIZE__))
#warning "cbor: a hardened build checks each std::u8string with simdutf, and simdutf was not found"
#endif

namespace cbor::detail
{

template <byte B, string T> constexpr void assign_string(T &value, std::span<const B> content)
{
    using element = std::ranges::range_value_t<T>;
    if constexpr (std::ranges::view<T>) {
        value = T{view_as<element>(content)};
    } else if constexpr (std::same_as<element, B>) {
        value.assign(content.begin(), content.end());
    } else if constexpr (!byte<element>) {
        value.assign_range(content | std::views::transform(cast_to<element>));
    } else {
        if consteval {
            value.assign_range(content | std::views::transform(cast_to<element>));
        } else {
            const std::span<const element> same_bytes = view_as<element>(content);
            value.assign(same_bytes.begin(), same_bytes.end());
        }
    }
}

constexpr std::size_t count_of_octets_of(char32_t scalar_value) noexcept
{
    return std::size_t{1} + std::size_t{scalar_value > rfc3629::last_character_of_one_octet} +
           std::size_t{scalar_value > rfc3629::last_character_of_two_octets} +
           std::size_t{scalar_value > rfc3629::last_character_of_three_octets};
}

constexpr bool is_a_unicode_scalar_value(char32_t value) noexcept
{
    return value <= rfc3629::last_character_of_four_octets &&
           (value < rfc3629::first_surrogate || value > rfc3629::last_surrogate);
}

template <character T>
inline constexpr std::size_t most_octets_of_one =
    std::same_as<T, char8_t>    ? count_of_octets_of(rfc3629::last_character_of_one_octet)
    : std::same_as<T, char16_t> ? count_of_octets_of(rfc3629::last_character_of_three_octets)
                                : rfc3629::most_octets_of_a_character;

struct character_and_its_octets {
    char32_t scalar_value;
    std::size_t count_of_octets;
};

template <byte B> constexpr character_and_its_octets first_character_of(std::span<const B> content) noexcept
{
    if (content.empty()) [[unlikely]]
        return {};
    const std::uint8_t first = to_uint8(content.front());
    const std::size_t count = first < rfc3629::tail_octet             ? 1
                              : first < rfc3629::first_octet_of_two   ? 0
                              : first < rfc3629::first_octet_of_three ? 2
                              : first < rfc3629::first_octet_of_four  ? 3
                              : first < rfc3629::first_octet_of_none  ? 4
                                                                      : 0;
    if (count == 0 || count > content.size()) [[unlikely]]
        return {};
    const std::uint8_t bits_of_the_first_octet =
        count == 1
            ? first
            : static_cast<std::uint8_t>(first & (unsigned{rfc3629::bits_of_a_tail_octet} >> (count - 1)));
    char32_t scalar_value = bits_of_the_first_octet;
    for (const B octet : content.first(count).subspan(1)) {
        const std::uint8_t tail = to_uint8(octet);
        if ((tail & ~unsigned{rfc3629::bits_of_a_tail_octet}) != rfc3629::tail_octet) [[unlikely]]
            return {};
        scalar_value = (scalar_value << rfc3629::count_of_bits_of_a_tail_octet) |
                       static_cast<char32_t>(tail & rfc3629::bits_of_a_tail_octet);
    }
    if (!is_a_unicode_scalar_value(scalar_value) || count_of_octets_of(scalar_value) != count) [[unlikely]]
        return {};
    return {scalar_value, count};
}

template <byte B, character T>
[[gnu::always_inline]] constexpr bool set_the_character(T &value, std::span<const B> content) noexcept
{
    const character_and_its_octets first = first_character_of(content);
    if (first.count_of_octets == 0 || first.count_of_octets != content.size()) [[unlikely]]
        return false;
    value = static_cast<T>(first.scalar_value);
    return true;
}

template <byte B, character T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found) || found.argument > most_octets_of_one<T>) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest() || !set_the_character(value, content.front())) [[unlikely]]
        return {};
    return content.rest();
}

#if defined(CBOR_CHECKS_UTF8)
template <class R> constexpr bool is_valid_utf8(const R &content) noexcept
{
    return simdutf::validate_utf8(content);
}
#endif

template <byte B, string T>
[[gnu::always_inline]] constexpr bool set_the_string(T &value, std::span<const B> content)
{
#if defined(CBOR_CHECKS_UTF8)
    if constexpr (is_a_checked_text_string<T>) {
        if (!is_valid_utf8(content)) [[unlikely]]
            return false;
    }
#endif
    assign_string(value, content);
    return true;
}

template <byte B, string T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found)) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest() || !set_the_string(value, content.front())) [[unlikely]]
        return {};
    return content.rest();
}

struct octets_of_a_character {
    std::array<std::byte, rfc3629::most_octets_of_a_character> octets;
    std::size_t count;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{octets}.first(count); }
};

constexpr octets_of_a_character octets_of(char32_t scalar_value) noexcept
{
    const std::size_t count = count_of_octets_of(scalar_value);
    std::array<std::byte, rfc3629::most_octets_of_a_character> octets{};
    const std::uint8_t marker_of_the_first_octet = count == 2   ? rfc3629::first_octet_of_two
                                                   : count == 3 ? rfc3629::first_octet_of_three
                                                   : count == 4 ? rfc3629::first_octet_of_four
                                                                : std::uint8_t{0};
    char32_t bits_left = scalar_value;
    for (std::byte &octet : std::span{octets}.first(count).subspan(1) | std::views::reverse) {
        octet = static_cast<std::byte>(rfc3629::tail_octet | (bits_left & rfc3629::bits_of_a_tail_octet));
        bits_left >>= rfc3629::count_of_bits_of_a_tail_octet;
    }
    octets.front() = static_cast<std::byte>(marker_of_the_first_octet | bits_left);
    return {octets, count};
}

template <class S, character T> constexpr void append(S &sink, T value)
{
    const auto scalar_value = char32_t{std::bit_cast<std::make_unsigned_t<T>>(value)};
    if (!is_a_unicode_scalar_value(scalar_value) || count_of_octets_of(scalar_value) > most_octets_of_one<T>)
        [[unlikely]] {
        sink.has_invalid_utf8 = true;
        return;
    }
    const octets_of_a_character character = octets_of(scalar_value);
    sink.put(head_in_shortest_form(major_type::text_string, character.count).used());
    sink.put(character.used());
}

template <class S, string T> constexpr void append(S &sink, const T &value)
{
#if defined(CBOR_CHECKS_UTF8)
    if constexpr (is_a_checked_text_string<T>) {
        if (!is_valid_utf8(value)) [[unlikely]]
            sink.has_invalid_utf8 = true;
    }
#endif
    sink.put(head_in_shortest_form(major_type_of<T>, value.size()).used());
    sink.put(value);
}

} // namespace cbor::detail

#endif
