// The cursor over encoded bytes, the read and the write of the head of a data item, and the read of a string
// (RFC 8949, sections 3 and 3.1).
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
#include <limits>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__clang__) && defined(__has_cpp_attribute) && __has_cpp_attribute(clang::lifetime_capture_by)
#define CBOR_CAPTURED_BY(value) [[clang::lifetime_capture_by(value)]]
#else
#define CBOR_CAPTURED_BY(value)
#endif

namespace cbor
{

template <class B>
concept byte = std::same_as<B, std::byte> || std::same_as<B, unsigned char> || std::same_as<B, char>;

template <class R>
concept range_of_bytes = std::ranges::contiguous_range<R> && byte<std::ranges::range_value_t<R>>;

namespace detail
{

using rfc8949::major_type;

template <class T>
concept unsigned_integer =
    std::unsigned_integral<T> && !std::same_as<T, bool> && !std::same_as<T, char> &&
    !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> &&
    !std::same_as<T, char32_t>;

template <class T> inline constexpr bool is_a_copied_text_string = false;
template <class Traits, class A>
inline constexpr bool is_a_copied_text_string<std::basic_string<char, Traits, A>> = true;

template <class T> inline constexpr bool is_a_copied_byte_string = false;
template <class A> inline constexpr bool is_a_copied_byte_string<std::vector<std::byte, A>> = true;

template <class T>
concept text_string = is_a_copied_text_string<T> || std::same_as<T, std::string_view>;

template <class T>
concept byte_string = is_a_copied_byte_string<T> || std::same_as<T, std::span<const std::byte>>;

template <class T>
concept string = text_string<T> || byte_string<T>;

template <class T>
concept data_item = unsigned_integer<T> || string<T>;

template <class T> inline constexpr bool holds_a_view = std::ranges::view<T>;

template <class T>
inline constexpr major_type major_type_of = major_type::unsigned_integer;
template <text_string T> inline constexpr major_type major_type_of<T> = major_type::text_string;
template <byte_string T> inline constexpr major_type major_type_of<T> = major_type::byte_string;

template <byte B> constexpr std::uint8_t to_uint8(B from) noexcept
{
    return static_cast<std::uint8_t>(from);
}

template <byte To, byte From> constexpr std::span<const To> view_as(std::span<const From> bytes) noexcept
{
    if constexpr (std::same_as<To, From>)
        return bytes;
    else
        return std::span<const To>{reinterpret_cast<const To *>(bytes.data()), bytes.size()};
}

template <byte B> class cursor;

template <byte B> struct front_and_rest {
    std::span<const B> front;
    cursor<B> rest;
};

template <byte B> class cursor
{
    std::span<const B> bytes;
    constexpr explicit cursor(std::span<const B> rest) noexcept : bytes{rest} {}
    template <byte C> friend constexpr cursor<C> start_at(std::span<const C> encoded) noexcept;
    template <byte C> friend constexpr front_and_rest<C> split_at(cursor<C> at, std::uint64_t count) noexcept;

  public:
    constexpr cursor() noexcept = default;
    cursor(const cursor &) = delete;
    cursor &operator=(const cursor &) = delete;
    constexpr cursor(cursor &&) noexcept = default;
    constexpr cursor &operator=(cursor &&) noexcept = default;
    constexpr explicit operator bool() const noexcept { return bytes.data() != nullptr; }
    constexpr std::size_t remaining() const noexcept { return bytes.size(); }
};

template <byte B> constexpr cursor<B> start_at(std::span<const B> encoded) noexcept
{
    return cursor<B>{encoded};
}

template <byte B> constexpr front_and_rest<B> split_at(cursor<B> at, std::uint64_t count) noexcept
{
    if (count > at.bytes.size() || !at) [[unlikely]]
        return {};
    const auto checked_count = static_cast<std::size_t>(count);
    return {at.bytes.first(checked_count), cursor<B>{at.bytes.subspan(checked_count)}};
}

constexpr std::size_t count_of_following_bytes(std::uint8_t additional_information) noexcept
{
    return std::size_t{1} << (additional_information - rfc8949::least_information_with_following_bytes);
}

template <byte B>
constexpr cursor<B> read_head(cursor<B> at, major_type expected, std::uint64_t &argument) noexcept
{
    front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest) [[unlikely]]
        return {};
    const std::uint8_t initial_byte = to_uint8(initial.front.front());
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
    front_and_rest<B> following = split_at(std::move(initial.rest), count_of_following_bytes(information));
    if (!following.rest) [[unlikely]]
        return {};
    std::uint64_t in_network_byte_order = 0;
    for (const B next : following.front)
        in_network_byte_order = (in_network_byte_order << rfc8949::bits_of_a_byte) | to_uint8(next);
    argument = in_network_byte_order;
    return std::move(following.rest);
}

template <byte B, unsigned_integer T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    std::uint64_t argument = 0;
    cursor<B> next = read_head(std::move(at), major_type::unsigned_integer, argument);
    if (!next || !std::in_range<T>(argument)) [[unlikely]]
        return {};
    value = static_cast<T>(argument);
    return next;
}

template <byte B, string T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    using element = std::ranges::range_value_t<T>;
    std::uint64_t length = 0;
    cursor<B> after_the_head = read_head(std::move(at), major_type_of<T>, length);
    front_and_rest<B> content = split_at(std::move(after_the_head), length);
    if (!content.rest) [[unlikely]]
        return {};
    if constexpr (holds_a_view<T>) {
        value = T{view_as<element>(content.front)};
    } else if constexpr (std::same_as<element, B>) {
        value.assign(content.front.begin(), content.front.end());
    } else {
        if consteval {
            value.assign_range(content.front |
                               std::views::transform([](B from) { return static_cast<element>(from); }));
        } else {
            const std::span<const element> same_bytes = view_as<element>(content.front);
            value.assign(same_bytes.begin(), same_bytes.end());
        }
    }
    return std::move(content.rest);
}

template <byte B>
[[gnu::cold]] constexpr decode_result find_the_error_of_a_head(std::span<const B> encoded,
                                                               major_type expected) noexcept
{
    if (encoded.empty())
        return {encoded.size(), errc::unexpected_end};
    const std::size_t place_of_the_head = 0;
    const std::uint8_t initial_byte = to_uint8(encoded.front());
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
    return {place_of_the_head, errc{}};
}

template <data_item T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error(std::span<const B> encoded) noexcept
{
    const decode_result of_the_head = find_the_error_of_a_head(encoded, major_type_of<T>);
    if (of_the_head.ec != errc{})
        return of_the_head;
    if constexpr (unsigned_integer<T>)
        return {of_the_head.offset, errc::value_out_of_range};
    else
        return {encoded.size(), errc::unexpected_end};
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

struct shortest_head {
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(std::uint64_t)> bytes;
    std::size_t size;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{bytes}.first(size); }
};

constexpr shortest_head head_in_shortest_form(major_type major, std::uint64_t argument) noexcept
{
    const unsigned shifted_major = static_cast<unsigned>(std::to_underlying(major))
                                   << rfc8949::bits_of_additional_information;
    shortest_head head{};
    if (argument < rfc8949::least_information_with_following_bytes) {
        head.bytes.front() = static_cast<std::byte>(shifted_major | argument);
        head.size = rfc8949::size_of_initial_byte;
        return head;
    }
    const auto place = [&](const auto &wide) {
        std::ranges::copy(wide, head.bytes.begin());
        head.bytes.front() = static_cast<std::byte>(shifted_major | (std::to_integer<unsigned>(wide.front()) &
                                                                     rfc8949::mask_of_additional_information));
        head.size = wide.size();
    };
    if (std::in_range<std::uint8_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint8_t>(argument)));
    else if (std::in_range<std::uint16_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint16_t>(argument)));
    else if (std::in_range<std::uint32_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint32_t>(argument)));
    else
        place(head_in_native_width(major, argument));
    return head;
}

template <range_of_bytes R> constexpr std::span<const std::ranges::range_value_t<R>> bytes_of(const R &encoded) noexcept
{
    return std::span<const std::ranges::range_value_t<R>>{std::ranges::data(encoded), std::ranges::size(encoded)};
}

}
}

#endif
