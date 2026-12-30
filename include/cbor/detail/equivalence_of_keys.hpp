// The order of two data items of any kind, in which two equivalent keys of a map are equal (RFC 8949, section
// 5.6.1). https://www.rfc-editor.org/rfc/rfc8949#section-5.6.1
#ifndef CBOR_DETAIL_EQUIVALENCE_OF_KEYS_HPP
#define CBOR_DETAIL_EQUIVALENCE_OF_KEYS_HPP

#include "floating_point.hpp"
#include "head.hpp"

#include <algorithm>
#include <compare>
#include <cstdint>
#include <span>
#include <utility>

namespace cbor::detail
{

constexpr std::uint64_t bits_of_an_equivalent_number(const head &found) noexcept
{
    const std::uint64_t bits = bits_of_double_precision(found);
    const std::uint64_t magnitude =
        bits & ((std::uint64_t{1} << (binary64.bits_of_exponent + binary64.bits_of_significand)) - 1);
    const std::uint64_t infinity = binary64.greatest_exponent() << binary64.bits_of_significand;
    return magnitude == 0 || magnitude > infinity ? magnitude : bits;
}

constexpr std::weak_ordering order_of_the_heads(const head &left, const head &right) noexcept
{
    if (left.major != right.major)
        return left.major <=> right.major;
    const bool left_is_a_float = is_a_floating_point_number(left);
    const bool right_is_a_float = is_a_floating_point_number(right);
    if (left_is_a_float != right_is_a_float)
        return left_is_a_float <=> right_is_a_float;
    if (left_is_a_float)
        return bits_of_an_equivalent_number(left) <=> bits_of_an_equivalent_number(right);
    return left.argument <=> right.argument;
}

template <byte B>
constexpr std::weak_ordering order_of_the_items(std::span<const B> left, std::span<const B> right) noexcept
{
    cursor<B> at_left = start_at(left);
    cursor<B> at_right = start_at(right);
    while (at_left.remaining() != 0 && at_right.remaining() != 0) {
        head of_left{};
        head of_right{};
        at_left = read_head(std::move(at_left), of_left);
        at_right = read_head(std::move(at_right), of_right);
        if (!at_left || !at_right) [[unlikely]]
            return bool{at_left} <=> bool{at_right};
        const std::weak_ordering of_the_heads = order_of_the_heads(of_left, of_right);
        if (of_the_heads != 0)
            return of_the_heads;
        if (of_left.major == major_type::byte_string || of_left.major == major_type::text_string) {
            const front_and_rest<B> in_left = split_at(std::move(at_left), of_left.argument);
            const front_and_rest<B> in_right = split_at(std::move(at_right), of_right.argument);
            const std::weak_ordering of_the_contents = std::lexicographical_compare_three_way(
                in_left.front().begin(), in_left.front().end(), in_right.front().begin(),
                in_right.front().end(), [](B x, B y) { return to_uint8(x) <=> to_uint8(y); });
            if (of_the_contents != 0)
                return of_the_contents;
            at_left = in_left.rest();
            at_right = in_right.rest();
        }
    }
    return at_left.remaining() <=> at_right.remaining();
}

} // namespace cbor::detail

#endif
