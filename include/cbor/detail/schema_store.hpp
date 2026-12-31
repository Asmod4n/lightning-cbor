// The store of the items whose place the type gives.
#ifndef CBOR_DETAIL_SCHEMA_STORE_HPP
#define CBOR_DETAIL_SCHEMA_STORE_HPP

#include "schema_layout.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

template <std::size_t At, std::size_t N, std::size_t Size>
constexpr void store_the_bytes(std::span<std::byte, N> out, const std::array<std::byte, Size> &bytes) noexcept
{
    std::ranges::copy(bytes, out.template subspan<At, Size>().begin());
}

template <class T, std::size_t At, std::size_t N>
constexpr void store(std::span<std::byte, N> out, const T &value)
{
    if constexpr (schema_enumeration<T>) {
        store<std::underlying_type_t<T>, At>(out, std::to_underlying(value));
    } else if constexpr (schema_null<T>) {
        store_the_bytes<At>(out, data_item_of(nullptr));
    } else if constexpr (schema_float16<T>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint16_t>(value));
    } else if constexpr (tagged_wrapper<T>) {
        constexpr std::size_t place_of_the_content = At + tag_head_of<T>.size();
        store_the_bytes<At>(out, tag_head_of<T>);
        if constexpr (is_a_tagged_item<T>) {
            store<content_of_t<T>, place_of_the_content>(out, value.content);
        } else {
            if constexpr (date<T>) {
                if (!value.ok()) [[unlikely]]
                    throw_invalid_argument(date_is_not_valid);
            }
            store<content_of_t<T>, place_of_the_content>(out, time_on_the_wire<T>::content_of(value));
        }
    } else if constexpr (schema_unsigned<T>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::unsigned_integer, value);
    } else if constexpr (schema_signed<T>) {
        using argument = std::make_unsigned_t<T>;
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     value < 0 ? major_type::negative_integer : major_type::unsigned_integer,
                                     static_cast<argument>(value < 0 ? ~static_cast<std::uint64_t>(value)
                                                                     : static_cast<std::uint64_t>(value)));
    } else if constexpr (std::same_as<T, float>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint32_t>(value));
    } else if constexpr (std::same_as<T, double>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint64_t>(value));
    } else if constexpr (extended_time_or_duration<T>) {
        using D = typename duration_of_the_extended_type<T>::type;
        D since{};
        if constexpr (is_an_extended_time<T>)
            since = value.time_since_epoch();
        else
            since = value;
        const seconds_and_fraction parts = seconds_and_fraction_of(since);
        constexpr std::size_t place_of_the_seconds = At + place_of_the_seconds_of_rfc9581<T>;
        constexpr std::array heads_before_the_seconds =
            concatenation_of(tag_head_of<T>, heads_before_the_seconds_of_rfc9581<D>);
        store_the_bytes<At>(out, heads_before_the_seconds);
        store<std::int64_t, place_of_the_seconds>(out, parts.seconds);
        if constexpr (has_a_fraction_on_the_wire<D>) {
            store_the_bytes<place_of_the_seconds + size_of_the_seconds>(out,
                                                                        key_of_the_fraction_of_rfc9581<D>);
            store<std::uint32_t, place_of_the_seconds + place_of_the_fraction_behind_the_seconds<D>>(
                out, static_cast<std::uint32_t>(
                         std::clamp<std::int64_t>(parts.fraction, 0, greatest_fraction_of_a_second_of<D>)));
        }
    } else if constexpr (schema_leaf<T>) {
        store_the_bytes<At>(out, data_item_of(value));
    } else if constexpr (typed_std_array<T>) {
        constexpr std::size_t size_of_one = size_of_an_element<T>();
        store_the_bytes<At>(out, heads_of<T>);
        std::span<std::byte> rest =
            out.template subspan<At + heads_of<T>.size(), std::tuple_size_v<T> * size_of_one>();
        for (const typename T::value_type element : value) {
            std::ranges::copy(little_endian_bytes_of(element), rest.template first<size_of_one>().begin());
            rest = rest.subspan(size_of_one);
        }
    } else if constexpr (byte_string_of_fixed_size<T>) {
        store_the_bytes<At>(out, heads_of<T>);
        store_the_bytes<At + heads_of<T>.size()>(out, value);
    } else if constexpr (is_a_std_array<T>) {
        store_the_bytes<At>(out, heads_of<T>);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store<typename T::value_type, At + offset_of_the_element<T, I>()>(out, std::get<I>(value)), ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        store_the_bytes<At>(out, heads_of<T>);
        const auto store_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                store<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(out, member<I>(value));
        };
        [&]<std::size_t... I> CBOR_ALWAYS_INLINE(std::index_sequence<I...>) {
            (store_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T>
    requires has_a_fixed_size<T>
constexpr std::array<std::byte, encoded_size_of<T>()> encoded(const T &value)
{
    std::array<std::byte, encoded_size_of<T>()> bytes{};
    store<T, 0>(std::span{bytes}, value);
    return bytes;
}

template <byte B, class T> constexpr void store_the_item_at_the_start_of(std::span<B> out, const T &value)
{
    constexpr std::size_t size = encoded_size_of<T>();
    const std::span<B, size> room = out.template first<size>();
    if constexpr (std::same_as<B, std::byte>) {
        store<T, 0>(room, value);
    } else {
        if consteval {
            const std::array<std::byte, size> bytes = encoded(value);
            copy_as(std::span<const std::byte>{bytes}, std::span<B>{room});
        } else {
            store<T, 0>(std::as_writable_bytes(room), value);
        }
    }
}

} // namespace cbor::detail

#endif
