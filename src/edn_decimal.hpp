// The double that is nearest to a decimal number of up to 19 digits, without std::from_chars for the usual
// numbers. The two ways are those of read_num of yyjson 0.12.0, written in C++.
// https://github.com/ibireme/yyjson, Copyright (c) 2020 YaoYuan, MIT License: Permission is hereby granted,
// free of charge, to any person obtaining a copy of this software and associated documentation files (the
// "Software"), to deal in the Software without restriction, including without limitation the rights to use,
// copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
// persons to whom the Software is furnished to do so, subject to the following conditions: The above
// copyright notice and this permission notice shall be included in all copies or substantial portions of the
// Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
// NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN
// NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
// WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
// SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
#ifndef CBOR_SRC_EDN_DECIMAL_HPP
#define CBOR_SRC_EDN_DECIMAL_HPP

#include <cbor/detail/access.hpp>
#include <cbor/detail/bignum.hpp>
#include <cbor/detail/characters_to_read.hpp>

#include <array>
#include <bit>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace cbor::detail::edn
{

inline constexpr std::size_t digits_that_always_fit = std::numeric_limits<std::uint64_t>::digits10;

struct run_of_digits {
    std::uint64_t number;
    std::size_t count;
};

[[gnu::always_inline]] constexpr run_of_digits digits_at_the_start_of(std::string_view text,
                                                                      std::uint64_t number_before) noexcept
{
    constexpr std::size_t digits_of_a_block = digits_that_always_fit + 1;
    run_of_digits run{number_before, 0};
    const auto takes = [&run](char c) __attribute__((always_inline)) {
        const unsigned digit = unsigned{to_uint8(c)} - unsigned{to_uint8('0')};
        if (digit >= unsigned{base_ten})
            return false;
        run.number = run.number * unsigned{base_ten} + digit;
        ++run.count;
        return true;
    };
    std::string_view rest = text;
    if (rest.size() >= digits_of_a_block) [[likely]] {
        const auto block = std::span<const char>{rest}.first<digits_of_a_block>();
        const auto takes_all =
            [block, &takes]<std::size_t... places>(std::index_sequence<places...>)
                __attribute__((always_inline)) { return (takes(block.subspan<places>().front()) && ...); };
        if (!takes_all(std::make_index_sequence<digits_of_a_block>{})) [[likely]]
            return run;
        rest.remove_prefix(digits_of_a_block);
    }
    for (const char c : rest)
        if (!takes(c))
            break;
    return run;
}

inline constexpr bool arithmetic_of_doubles_is_exact = FLT_EVAL_METHOD == 0 || FLT_EVAL_METHOD == 1;
inline constexpr unsigned digits_of_a_double = std::numeric_limits<double>::digits;
inline constexpr std::uint64_t first_integer_with_a_gap_behind_it = std::uint64_t{1} << digits_of_a_double;
inline constexpr std::array exact_powers_of_ten{1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                                                1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                                1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
#if defined(__SIZEOF_INT128__)

inline constexpr unsigned bits_of_128_bits = 2 * bits_of_64_bits;
inline constexpr std::size_t powers_of_ten_below_128_bits =
    std::numeric_limits<unsigned_integer_of_128_bits>::digits10;

struct reciprocal_of_a_power_of_ten {
    std::uint64_t upper;
    std::uint64_t lower;
    unsigned width_of_the_power;
};

consteval reciprocal_of_a_power_of_ten reciprocal_of(unsigned_integer_of_128_bits power)
{
    unsigned width = 0;
    for (unsigned_integer_of_128_bits rest = power; rest != 0; rest >>= 1U)
        ++width;
    unsigned_integer_of_128_bits remainder = unsigned_integer_of_128_bits{1} << (width - 1);
    unsigned_integer_of_128_bits quotient = 0;
    for (unsigned bit = 0; bit < bits_of_128_bits; ++bit) {
        const bool is_carried = (remainder >> (bits_of_128_bits - 1)) != 0;
        remainder <<= 1U;
        quotient <<= 1U;
        if (is_carried || remainder >= power) {
            remainder -= power;
            quotient |= 1U;
        }
    }
    return {static_cast<std::uint64_t>(quotient >> bits_of_64_bits), static_cast<std::uint64_t>(quotient),
            width};
}

inline constexpr auto reciprocals_of_the_powers_of_ten = [] {
    std::array<reciprocal_of_a_power_of_ten, powers_of_ten_below_128_bits> reciprocals{};
    unsigned_integer_of_128_bits power = 1;
    for (reciprocal_of_a_power_of_ten &reciprocal : reciprocals) {
        power *= unsigned{base_ten};
        reciprocal = reciprocal_of(power);
    }
    return reciprocals;
}();

[[gnu::always_inline]] constexpr std::optional<double> quotient_by_a_power_of_ten(std::uint64_t significand,
                                                                                  std::size_t power) noexcept
{
    constexpr unsigned stored_bits = digits_of_a_double - 1;
    constexpr unsigned bits_behind_the_digits = bits_of_64_bits - digits_of_a_double;
    constexpr std::uint64_t half_of_the_last_digit = std::uint64_t{1} << (bits_behind_the_digits - 1);
    constexpr std::uint64_t bits_that_the_lower_half_can_change = half_of_the_last_digit / 2 - 1;
    constexpr unsigned bias_of_the_exponent = std::numeric_limits<double>::max_exponent - 1;
    constexpr std::uint64_t first_bit = std::uint64_t{1} << (bits_of_64_bits - 1);

    if (significand == 0 || power == 0 || power > reciprocals_of_the_powers_of_ten.size()) [[unlikely]]
        return std::nullopt;
    const reciprocal_of_a_power_of_ten &reciprocal = element_at(reciprocals_of_the_powers_of_ten, power - 1);
    const auto zeros = static_cast<unsigned>(std::countl_zero(significand));
    const std::uint64_t normalized = significand << zeros;
    const unsigned_integer_of_128_bits product = unsigned_integer_of_128_bits{normalized} * reciprocal.upper;
    auto high = static_cast<std::uint64_t>(product >> bits_of_64_bits);
    const std::uint64_t undecided = high & bits_that_the_lower_half_can_change;
    if (undecided == 0 || undecided == bits_that_the_lower_half_can_change) [[unlikely]] {
        const auto low = static_cast<std::uint64_t>(product);
        const unsigned_integer_of_128_bits product_below =
            unsigned_integer_of_128_bits{normalized} * reciprocal.lower;
        const std::uint64_t sum = low + static_cast<std::uint64_t>(product_below >> bits_of_64_bits);
        if (sum == 0 || sum == std::numeric_limits<std::uint64_t>::max())
            return std::nullopt;
        high += sum < low ? 1 : 0;
    }
    const unsigned shift = high < first_bit ? 1 : 0;
    high <<= shift;
    unsigned exponent =
        bias_of_the_exponent + bits_of_64_bits - zeros - reciprocal.width_of_the_power - shift;
    if ((high & half_of_the_last_digit) != 0) {
        high += half_of_the_last_digit;
        if (high < half_of_the_last_digit) {
            high = first_bit;
            ++exponent;
        }
    }
    constexpr std::uint64_t mask_of_the_stored_bits = (std::uint64_t{1} << stored_bits) - 1;
    return std::bit_cast<double>((std::uint64_t{exponent} << stored_bits) |
                                 ((high >> bits_behind_the_digits) & mask_of_the_stored_bits));
}

#else

constexpr std::optional<double> quotient_by_a_power_of_ten(std::uint64_t, std::size_t) noexcept
{
    return std::nullopt;
}

#endif

[[gnu::always_inline]] constexpr std::optional<double> nearest_double_of(std::uint64_t significand,
                                                                         std::int64_t power_of_ten) noexcept
{
    const auto magnitude = static_cast<std::size_t>(power_of_ten < 0 ? -power_of_ten : power_of_ten);
    if (arithmetic_of_doubles_is_exact && significand < first_integer_with_a_gap_behind_it &&
        magnitude < exact_powers_of_ten.size()) {
        const double power = element_at(exact_powers_of_ten, magnitude);
        const auto number = static_cast<double>(significand);
        return power_of_ten < 0 ? number / power : number * power;
    }
    if (power_of_ten >= 0)
        return std::nullopt;
    return quotient_by_a_power_of_ten(significand, magnitude);
}

} // namespace cbor::detail::edn

#endif
