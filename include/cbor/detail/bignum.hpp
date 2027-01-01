// The read and the write of a bignum (RFC 8949, section 3.4.3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3.4.3
#ifndef CBOR_DETAIL_BIGNUM_HPP
#define CBOR_DETAIL_BIGNUM_HPP

#include "head_write.hpp"
#include "read.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <utility>

namespace cbor::detail
{

#if defined(__SIZEOF_INT128__)
inline constexpr std::size_t bytes_of_128_bits = sizeof(unsigned_integer_of_128_bits);
inline constexpr std::size_t bytes_of_64_bits = sizeof(std::uint64_t);
inline constexpr unsigned bits_of_64_bits = std::numeric_limits<std::uint64_t>::digits;

template <byte B>
constexpr unsigned_integer_of_128_bits
number_of_16_bytes_in_network_byte_order(std::span<const B, bytes_of_128_bits> bytes) noexcept
{
    const std::uint64_t upper =
        std::byteswap(from_little_endian<std::uint64_t, B>(bytes.template first<bytes_of_64_bits>()));
    const std::uint64_t lower =
        std::byteswap(from_little_endian<std::uint64_t, B>(bytes.template last<bytes_of_64_bits>()));
    return (unsigned_integer_of_128_bits{upper} << bits_of_64_bits) | lower;
}

template <byte B>
constexpr bool the_content_of_the_bignum_gives_the_number(std::span<const B> content,
                                                          std::span<const B> from_the_content,
                                                          unsigned_integer_of_128_bits &number) noexcept
{
    if (content.size() > bytes_of_128_bits) [[unlikely]] {
        const std::span<const B> before_the_last_16 = content.first(content.size() - bytes_of_128_bits);
        if (!std::ranges::all_of(before_the_last_16, [](B one) { return to_uint8(one) == 0; })) [[unlikely]]
            return false;
        number = number_of_16_bytes_in_network_byte_order(content.template last<bytes_of_128_bits>());
        return true;
    }
    if (content.empty()) [[unlikely]] {
        number = 0;
        return true;
    }
    const unsigned bits_behind_the_content =
        static_cast<unsigned>(bytes_of_128_bits - content.size()) * rfc8949::bits_of_a_byte;
    if (from_the_content.size() >= bytes_of_128_bits) [[likely]] {
        number =
            number_of_16_bytes_in_network_byte_order(from_the_content.template first<bytes_of_128_bits>()) >>
            bits_behind_the_content;
        return true;
    }
    std::array<B, bytes_of_128_bits> at_the_end_of_16_bytes{};
    std::ranges::copy(content, std::span{at_the_end_of_16_bytes}.last(content.size()).begin());
    number = number_of_16_bytes_in_network_byte_order(
        std::span<const B, bytes_of_128_bits>{at_the_end_of_16_bytes});
    return true;
}

template <integer_of_128_bits T>
constexpr bool the_number_and_its_sign_give_the_value(unsigned_integer_of_128_bits number, bool is_negative,
                                                      T &value) noexcept
{
    if constexpr (std::same_as<T, signed_integer_of_128_bits>) {
        constexpr unsigned_integer_of_128_bits two_to_the_power_127 =
            unsigned_integer_of_128_bits{1} << (rfc8949::bits_of_a_byte * bytes_of_128_bits - 1);
        if (number >= two_to_the_power_127) [[unlikely]]
            return false;
        value = static_cast<T>(is_negative ? ~number : number);
        return true;
    } else {
        value = number;
        return !is_negative;
    }
}

template <source_of_heads S, integer_of_128_bits T>
constexpr S read(S at, T &value) noexcept(gives_heads_with_no_exception<S>)
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (found.major != major_type::tag) {
        const T number{found.argument};
        if constexpr (std::same_as<T, signed_integer_of_128_bits>)
            value = found.major == major_type::negative_integer ? T{-1} - number : number;
        else
            value = number;
        return next;
    }
    const bool is_negative = found.argument == tag_of_a_negative_bignum;
    head of_the_bytes{};
    next = read_head(std::move(next), of_the_bytes);
    const content_and_rest_of<S> content = split_at(next, of_the_bytes.argument);
    unsigned_integer_of_128_bits number = 0;
    if (!content.rest() || of_the_bytes.major != major_type::byte_string ||
        !the_content_of_the_bignum_gives_the_number(content.front(), next.remaining_bytes(), number) ||
        !the_number_and_its_sign_give_the_value(number, is_negative, value)) [[unlikely]]
        return {};
    return content.rest();
}

template <source_of_heads S> constexpr S read(S at, bignum &value) noexcept(gives_heads_with_no_exception<S>)
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<bignum>(found)) [[unlikely]]
        return {};
    if (found.major == major_type::unsigned_integer) {
        fills_a_bignum::with(value, unsigned_bignum{found.argument});
        return next;
    }
    if (found.major == major_type::negative_integer) {
        fills_a_bignum::with(value, static_cast<negative_bignum>(~unsigned_bignum{found.argument}));
        return next;
    }
    const bool is_negative = found.argument == tag_of_a_negative_bignum;
    head of_the_bytes{};
    next = read_head(std::move(next), of_the_bytes);
    const content_and_rest_of<S> content = split_at(next, of_the_bytes.argument);
    if (!content.rest() || of_the_bytes.major != major_type::byte_string) [[unlikely]]
        return {};
    unsigned_bignum number = 0;
    negative_bignum negative = 0;
    const bool fits_128_bits =
        the_content_of_the_bignum_gives_the_number(content.front(), next.remaining_bytes(), number);
    if (fits_128_bits && !is_negative)
        fills_a_bignum::with(value, number);
    else if (fits_128_bits && the_number_and_its_sign_give_the_value(number, is_negative, negative))
        fills_a_bignum::with(value, negative);
    else
        fills_a_bignum::with(value, bignum_content{is_negative, view_as<std::byte>(content.front())});
    return content.rest();
}
#endif

#if defined(__SIZEOF_INT128__)
constexpr std::array<std::byte, bytes_of_128_bits>
bytes_in_network_byte_order_of(unsigned_integer_of_128_bits number) noexcept
{
    const auto upper = static_cast<std::uint64_t>(number >> bits_of_64_bits);
    const auto lower = static_cast<std::uint64_t>(number & std::numeric_limits<std::uint64_t>::max());
    const std::array<std::uint64_t, 2> in_network_byte_order{
        std::endian::native == std::endian::little ? std::byteswap(upper) : upper,
        std::endian::native == std::endian::little ? std::byteswap(lower) : lower};
    return std::bit_cast<std::array<std::byte, bytes_of_128_bits>>(in_network_byte_order);
}

template <class S>
constexpr void append_the_number_and_its_sign(S &sink, unsigned_integer_of_128_bits number, bool is_negative)
{
    const auto upper = static_cast<std::uint64_t>(number >> bits_of_64_bits);
    const auto lower = static_cast<std::uint64_t>(number & std::numeric_limits<std::uint64_t>::max());
    if (upper == 0) {
        sink.put_head(head_in_shortest_form(
            is_negative ? major_type::negative_integer : major_type::unsigned_integer, lower));
        return;
    }
    const std::array<std::byte, bytes_of_128_bits> bytes = bytes_in_network_byte_order_of(number);
    const auto leading_zero_bytes =
        static_cast<std::size_t>(std::countl_zero(upper)) / rfc8949::bits_of_a_byte;
    const std::span<const std::byte> without_leading_zeroes =
        std::span<const std::byte>{bytes}.subspan(leading_zero_bytes);
    sink.put_head(head_in_shortest_form(major_type::tag,
                                        is_negative ? tag_of_a_negative_bignum : tag_of_an_unsigned_bignum));
    sink.put_head(head_in_shortest_form(major_type::byte_string, without_leading_zeroes.size()));
    sink.put(without_leading_zeroes);
}

template <class S, integer_of_128_bits T> constexpr void append(S &sink, const T &value)
{
    bool is_negative = false;
    if constexpr (std::same_as<T, signed_integer_of_128_bits>)
        is_negative = value < 0;
    const auto as_stored = static_cast<unsigned_integer_of_128_bits>(value);
    append_the_number_and_its_sign(sink, is_negative ? ~as_stored : as_stored, is_negative);
}
#endif

template <class S, is_the_bignum T> constexpr void append(S &, const T &)
{
    static_assert(false, "cbor: a cbor::bignum is read and is not written: write an integer of 128 bits");
}

} // namespace cbor::detail

#endif
