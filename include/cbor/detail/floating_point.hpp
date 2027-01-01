// The floating-point numbers in three widths (RFC 8949, sections 3.3 and 4.1, and appendix D).
// https://www.rfc-editor.org/rfc/rfc8949#appendix-D
#ifndef CBOR_DETAIL_FLOATING_POINT_HPP
#define CBOR_DETAIL_FLOATING_POINT_HPP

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

struct binary_format {
    unsigned bits_of_exponent;
    unsigned bits_of_significand;
    constexpr std::uint64_t greatest_exponent() const noexcept
    {
        return (std::uint64_t{1} << bits_of_exponent) - 1;
    }
    constexpr std::uint64_t mask_of_significand() const noexcept
    {
        return (std::uint64_t{1} << bits_of_significand) - 1;
    }
    constexpr std::uint64_t bias() const noexcept { return greatest_exponent() >> 1U; }
};
inline constexpr binary_format binary16{5, 10};
inline constexpr binary_format binary32{8, 23};
inline constexpr binary_format binary64{11, 52};

constexpr std::uint64_t bits_in_a_wider_format(std::uint64_t bits, binary_format from,
                                               binary_format to) noexcept
{
    const std::uint64_t sign = bits >> (from.bits_of_exponent + from.bits_of_significand);
    const std::uint64_t exponent = (bits >> from.bits_of_significand) & from.greatest_exponent();
    const std::uint64_t significand = bits & from.mask_of_significand();
    const unsigned more_bits_of_significand = to.bits_of_significand - from.bits_of_significand;
    const std::uint64_t wider_sign = sign << (to.bits_of_exponent + to.bits_of_significand);
    if (exponent == from.greatest_exponent())
        return wider_sign | (to.greatest_exponent() << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (exponent != 0)
        return wider_sign | ((exponent - from.bias() + to.bias()) << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (significand == 0)
        return wider_sign;
    const auto bits_of_uint64 = unsigned{std::numeric_limits<std::uint64_t>::digits};
    const auto leading_zeros =
        static_cast<unsigned>(std::countl_zero(significand)) - (bits_of_uint64 - from.bits_of_significand);
    const std::uint64_t normalized = (significand << (leading_zeros + 1)) & from.mask_of_significand();
    return wider_sign | ((to.bias() - from.bias() - leading_zeros) << to.bits_of_significand) |
           (normalized << more_bits_of_significand);
}

constexpr std::uint64_t bits_of_double_precision(const head &found) noexcept
{
    if (found.information == rfc8949::information_of_half_precision)
        return bits_in_a_wider_format(found.argument, binary16, binary64);
    if (found.information == rfc8949::information_of_single_precision)
        return bits_in_a_wider_format(found.argument, binary32, binary64);
    return found.argument;
}

constexpr std::uint64_t bits_in_a_narrower_format(std::uint64_t bits, binary_format from,
                                                  binary_format to) noexcept
{
    const std::uint64_t sign = bits >> (from.bits_of_exponent + from.bits_of_significand);
    const std::uint64_t exponent = (bits >> from.bits_of_significand) & from.greatest_exponent();
    const std::uint64_t significand = bits & from.mask_of_significand();
    const unsigned fewer_bits_of_significand = from.bits_of_significand - to.bits_of_significand;
    const std::uint64_t narrower_sign = sign << (to.bits_of_exponent + to.bits_of_significand);
    const std::uint64_t least_exponent_of_a_normal_number = from.bias() - to.bias() + 1;
    if (exponent == from.greatest_exponent())
        return narrower_sign | (to.greatest_exponent() << to.bits_of_significand) |
               (significand >> fewer_bits_of_significand);
    if (exponent >= least_exponent_of_a_normal_number) {
        const std::uint64_t narrower_exponent = exponent - (from.bias() - to.bias());
        if (narrower_exponent >= to.greatest_exponent())
            return 0;
        return narrower_sign | (narrower_exponent << to.bits_of_significand) |
               (significand >> fewer_bits_of_significand);
    }
    const std::uint64_t places_below_the_normal_numbers = least_exponent_of_a_normal_number - exponent;
    if (exponent == 0 || places_below_the_normal_numbers > to.bits_of_significand)
        return narrower_sign;
    const std::uint64_t with_the_leading_one = (std::uint64_t{1} << from.bits_of_significand) | significand;
    return narrower_sign |
           ((with_the_leading_one >> fewer_bits_of_significand) >> places_below_the_normal_numbers);
}

constexpr bool narrow_with_no_loss(double wide, float &narrow) noexcept
{
    const auto bits = std::bit_cast<std::uint64_t>(wide);
    const std::uint64_t single = bits_in_a_narrower_format(bits, binary64, binary32);
    if (bits_in_a_wider_format(single, binary32, binary64) != bits) [[unlikely]]
        return false;
    narrow = std::bit_cast<float>(static_cast<std::uint32_t>(single));
    return true;
}

template <floating_point T>
constexpr bool the_integer_gives_the_number_with_no_loss(const head &found, T &value) noexcept
{
    if (!is_an_integer(found)) [[unlikely]]
        return false;
    const bool is_negative = found.major == major_type::negative_integer;
    if (is_negative && found.argument == std::numeric_limits<std::uint64_t>::max()) {
        value = T{2} * static_cast<T>(std::numeric_limits<std::int64_t>::min());
        return true;
    }
    const std::uint64_t magnitude = found.argument + std::uint64_t{is_negative};
    if (std::bit_width(magnitude) - std::countr_zero(magnitude) > std::numeric_limits<T>::digits) [[unlikely]]
        return false;
    value = is_negative ? -static_cast<T>(magnitude) : static_cast<T>(magnitude);
    return true;
}

template <source_of_items S, floating_point T>
CBOR_ALWAYS_INLINE constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (!is_a_floating_point_number(found)) [[unlikely]] {
        if (!the_integer_gives_the_number_with_no_loss(found, value)) [[unlikely]]
            return {};
        return next;
    }
    const double wide = std::bit_cast<double>(bits_of_double_precision(found));
    if constexpr (std::same_as<T, double>) {
        value = wide;
    } else {
        if (!narrow_with_no_loss(wide, value)) [[unlikely]]
            return {};
    }
    return next;
}

CBOR_ALWAYS_INLINE constexpr shortest_head
float_in_shortest_form(std::uint64_t bits_of_double_precision) noexcept
{
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    constexpr std::uint64_t dropped_by_single_precision =
        (std::uint64_t{1} << (binary64.bits_of_significand - binary32.bits_of_significand)) - 1;
    constexpr std::uint64_t dropped_by_half_precision =
        (std::uint64_t{1} << (binary32.bits_of_significand - binary16.bits_of_significand)) - 1;
    std::uint64_t bits = bits_of_double_precision;
    unsigned information = rfc8949::information_of_double_precision;
    unsigned bytes_of_the_number = sizeof(std::uint64_t);
    if ((bits & dropped_by_single_precision) == 0) {
        const std::uint64_t single = bits_in_a_narrower_format(bits, binary64, binary32);
        if (bits_in_a_wider_format(single, binary32, binary64) == bits) {
            bits = single;
            information = rfc8949::information_of_single_precision;
            bytes_of_the_number = sizeof(std::uint32_t);
            const std::uint64_t half = bits_in_a_narrower_format(single, binary32, binary16);
            if ((single & dropped_by_half_precision) == 0 &&
                bits_in_a_wider_format(half, binary16, binary32) == single) {
                bits = half;
                information = rfc8949::information_of_half_precision;
                bytes_of_the_number = sizeof(std::uint16_t);
            }
        }
    }
    const std::uint64_t first_at_the_top =
        bits << (bits_of_the_argument - rfc8949::bits_of_a_byte * bytes_of_the_number);
    shortest_head head{};
    head.bytes.front() = static_cast<std::byte>(initial_byte_of(major_type::simple_or_float, information));
    std::ranges::copy(
        std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            std::endian::native == std::endian::little ? std::byteswap(first_at_the_top) : first_at_the_top),
        std::span{head.bytes}.subspan(rfc8949::size_of_initial_byte).begin());
    head.size = rfc8949::size_of_initial_byte + bytes_of_the_number;
    return head;
}

} // namespace cbor::detail

#endif
