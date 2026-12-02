// cbor::schema: a plain struct of the user becomes CBOR in which every item has one fixed size, so the place of
// each member is known at compile time (RFC 8949, section 3). The bytes are well-formed and valid CBOR; they
// are not deterministically encoded in the sense of section 4.2, because a number keeps the width of its type.
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_SCHEMA_HPP
#define CBOR_SCHEMA_HPP

#include "core.hpp"
#include "members.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor
{
namespace detail
{

static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == sizeof(std::uint32_t));
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(std::uint64_t));
static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big);

template <class T, class... Ts>
concept one_of = (std::same_as<T, Ts> || ...);

template <class T>
concept schema_unsigned = one_of<T, std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t>;

template <class T>
concept schema_signed = one_of<T, std::int8_t, std::int16_t, std::int32_t, std::int64_t>;

template <class T>
concept schema_leaf = schema_unsigned<T> || schema_signed<T> || floating_point<T> || boolean<T>;

template <class T> inline constexpr bool is_a_schema_type = schema_leaf<T>;
template <class T, std::size_t... I>
constexpr bool every_member_is_a_schema_type(std::index_sequence<I...>) noexcept
{
    return (is_a_schema_type<type_of_member<I, T>> && ...);
}
template <structure T>
inline constexpr bool is_a_schema_type<T> =
    every_member_is_a_schema_type<T>(std::make_index_sequence<count_of_members<T>>{});

template <class T>
concept schema_struct = structure<T> && is_a_schema_type<T> && std::default_initializable<T>;

template <std::size_t Count> struct array_of {
};

template <class T> constexpr std::size_t encoded_size_of() noexcept;

template <class T, std::size_t... I> constexpr std::size_t sum_of_the_sizes_of_members(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + encoded_size_of<type_of_member<I, T>>());
}

template <class T> constexpr std::size_t size_of_the_head_of_the_array() noexcept
{
    return head_in_shortest_form(major_type::array, count_of_members<T>).size;
}

template <class T> constexpr std::size_t encoded_size_of() noexcept
{
    if constexpr (boolean<T>)
        return rfc8949::size_of_initial_byte;
    else if constexpr (schema_leaf<T>)
        return std::saturating_add(rfc8949::size_of_initial_byte, sizeof(T));
    else
        return std::saturating_add(size_of_the_head_of_the_array<T>(),
                            sum_of_the_sizes_of_members<T>(std::make_index_sequence<count_of_members<T>>{}));
}

template <class T, std::size_t I> constexpr std::size_t offset_of_the_member() noexcept
{
    return std::saturating_add(size_of_the_head_of_the_array<T>(),
                        sum_of_the_sizes_of_members<T>(std::make_index_sequence<I>{}));
}

template <std::size_t At> using place = std::integral_constant<std::size_t, At>;

// Calls give(what, place) for the head of each array and for each leaf of T, in the order of the bytes, and
// stops at the first call that gives false.
template <class T, std::size_t At, class Give> constexpr bool visit_the_layout(Give &give)
{
    if constexpr (schema_leaf<T>) {
        return give(std::type_identity<T>{}, place<At>{});
    } else {
        if (!give(array_of<count_of_members<T>>{}, place<At>{}))
            return false;
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (visit_the_layout<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(give) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <std::size_t At, std::size_t Size, byte B, std::size_t N>
constexpr std::span<const B, Size> part(std::span<const B, N> all) noexcept
{
    return all.template subspan<At, Size>();
}

template <std::size_t At, byte B, std::size_t N> constexpr std::uint8_t byte_at(std::span<const B, N> all) noexcept
{
    return to_uint8(part<At, rfc8949::size_of_initial_byte>(all).front());
}

template <std::unsigned_integral U, std::size_t At, byte B, std::size_t N>
constexpr U argument_after_the_head_at(std::span<const B, N> all) noexcept
{
    std::array<B, sizeof(U)> in_network_byte_order{};
    std::ranges::copy(part<At + rfc8949::size_of_initial_byte, sizeof(U)>(all), in_network_byte_order.begin());
    const U loaded = std::bit_cast<U>(in_network_byte_order);
    return std::endian::native == std::endian::little ? std::byteswap(loaded) : loaded;
}

inline constexpr std::uint8_t bit_of_the_negative_major_type =
    std::uint8_t{1} << rfc8949::bits_of_additional_information;
inline constexpr std::uint8_t every_bit = std::numeric_limits<std::uint8_t>::max();

template <schema_leaf T> constexpr std::uint8_t head_of() noexcept
{
    return to_uint8(data_item_of(T{}).front());
}

// The bits of the head that are the same for every value of T. A signed integer has the head of major type 0
// or 1, and a bool is false or true, so one bit of each is free.
template <schema_leaf T> constexpr std::uint8_t mask_of_the_head_of() noexcept
{
    if constexpr (schema_signed<T>)
        return every_bit ^ bit_of_the_negative_major_type;
    else if constexpr (boolean<T>)
        return every_bit ^ (rfc8949::information_of_false ^ rfc8949::information_of_true);
    else
        return every_bit;
}

template <byte B, std::size_t N> struct heads_are_compared {
    std::span<const B, N> all;
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place<At>) const noexcept
    {
        return (byte_at<At>(all) & mask_of_the_head_of<T>()) == head_of<T>();
    }
    template <std::size_t Count, std::size_t At> constexpr bool operator()(array_of<Count>, place<At>) const noexcept
    {
        const shortest_head expected = head_in_shortest_form(major_type::array, Count);
        return std::ranges::equal(expected.used(), all.subspan(At, expected.size), [](std::byte e, B found) {
            return std::to_integer<std::uint8_t>(e) == to_uint8(found);
        });
    }
};

template <byte B, std::size_t N> struct arguments_are_held_against_their_types {
    std::span<const B, N> all;
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place<At>) const noexcept
    {
        if constexpr (schema_signed<T>)
            return std::in_range<T>(argument_after_the_head_at<std::make_unsigned_t<T>, At>(all));
        else
            return true;
    }
    template <std::size_t Count, std::size_t At> constexpr bool operator()(array_of<Count>, place<At>) const noexcept
    {
        return true;
    }
};

// Wraps a check so that the place of the first item that fails it is kept.
template <class Check> struct first_place_that_fails {
    Check check;
    std::size_t found = 0;
    template <class What, std::size_t At> constexpr bool operator()(What what, place<At> at) noexcept
    {
        found = At;
        return check(what, at);
    }
};

template <class T, std::size_t At, byte B, std::size_t N> constexpr void load(std::span<const B, N> all, T &value) noexcept
{
    if constexpr (schema_unsigned<T>) {
        value = argument_after_the_head_at<T, At>(all);
    } else if constexpr (schema_signed<T>) {
        using argument = std::make_unsigned_t<T>;
        const argument found = argument_after_the_head_at<argument, At>(all);
        const bool is_negative = (byte_at<At>(all) & bit_of_the_negative_major_type) != 0;
        value = static_cast<T>(is_negative ? static_cast<argument>(~found) : found);
    } else if constexpr (std::same_as<T, float>) {
        value = std::bit_cast<float>(argument_after_the_head_at<std::uint32_t, At>(all));
    } else if constexpr (std::same_as<T, double>) {
        value = std::bit_cast<double>(argument_after_the_head_at<std::uint64_t, At>(all));
    } else if constexpr (boolean<T>) {
        value = byte_at<At>(all) == head_of<bool>() + (rfc8949::information_of_true - rfc8949::information_of_false);
    } else {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (load<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(all, member<I>(value)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T, std::size_t At, std::size_t N> constexpr void store(std::span<std::byte, N> out, const T &value) noexcept
{
    if constexpr (schema_leaf<T>) {
        std::ranges::copy(data_item_of(value), out.template subspan<At, encoded_size_of<T>()>().begin());
    } else {
        const shortest_head head = head_in_shortest_form(major_type::array, count_of_members<T>);
        std::ranges::copy(head.used(), out.template subspan<At, size_of_the_head_of_the_array<T>()>().begin());
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(out, member<I>(value)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <schema_struct T> constexpr std::array<std::byte, encoded_size_of<T>()> encoded(const T &value) noexcept
{
    std::array<std::byte, encoded_size_of<T>()> bytes{};
    store<T, 0>(std::span{bytes}, value);
    return bytes;
}

template <schema_struct T, byte B, std::size_t N>
[[gnu::cold]] constexpr decode_result find_the_error_of_the_layout(std::span<const B, N> all) noexcept
{
    first_place_that_fails<heads_are_compared<B, N>> heads{{all}};
    if (!visit_the_layout<T, 0>(heads))
        return {heads.found, errc::incorrect_type};
    first_place_that_fails<arguments_are_held_against_their_types<B, N>> arguments{{all}};
    visit_the_layout<T, 0>(arguments);
    return {arguments.found, errc::value_out_of_range};
}

}

namespace schema
{

/// Writes `value` to the start of `destination` as one data item of a fixed size.
template <byte B, std::size_t N, detail::schema_struct T>
constexpr encode_result encode(std::span<B, N> destination, const T &value) noexcept
{
    detail::fixed_sink<B> sink{destination};
    sink.put(detail::encoded(value));
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::output_too_small};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item of a fixed size.
template <byte B, class A, detail::schema_struct T>
constexpr void encode(std::vector<B, A> &destination, const T &value)
{
    detail::growing_sink<B, A> sink{destination};
    sink.put(detail::encoded(value));
}

/// Reads the data item at the start of `encoded` into `value`, and checks that each member has the type that
/// `T` states. `encoded` may be longer than the item. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct T> constexpr decode_result decode(const R &encoded, T &value) noexcept
{
    using B = std::ranges::range_value_t<R>;
    constexpr std::size_t size = detail::encoded_size_of<T>();
    const std::span<const B> bytes = detail::bytes_of(encoded);
    detail::front_and_rest<B> item = detail::split_at(detail::start_at(bytes), size);
    if (!item.rest) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    const std::span<const B, size> all = item.front.template first<size>();
    detail::heads_are_compared<B, size> heads{all};
    detail::arguments_are_held_against_their_types<B, size> arguments{all};
    if (!detail::visit_the_layout<T, 0>(heads) || !detail::visit_the_layout<T, 0>(arguments)) [[unlikely]] {
        value = T{};
        return detail::find_the_error_of_the_layout<T>(all);
    }
    detail::load<T, 0>(all, value);
    return {size, errc{}};
}

/// Reads the data item at the start of `encoded` into `value` for a peer that the program trusts. It checks
/// only that the item lies inside `encoded`. It does not check a type: where a head is not the one that `T`
/// states, the member gets some value of its type. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct T>
constexpr decode_result decode_trusted(const R &encoded, T &value) noexcept
{
    using B = std::ranges::range_value_t<R>;
    constexpr std::size_t size = detail::encoded_size_of<T>();
    const std::span<const B> bytes = detail::bytes_of(encoded);
    detail::front_and_rest<B> item = detail::split_at(detail::start_at(bytes), size);
    if (!item.rest) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    detail::load<T, 0>(item.front.template first<size>(), value);
    return {size, errc{}};
}

}
}

#endif
