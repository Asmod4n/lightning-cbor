// The check and the load of the items whose place the type gives, and the jump tables.
#ifndef CBOR_DETAIL_SCHEMA_LOAD_HPP
#define CBOR_DETAIL_SCHEMA_LOAD_HPP

#include "schema_layout.hpp"
#include "skip.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <ranges>
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
#include <simd>
#endif
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <std::size_t At, std::size_t Size, byte B, std::size_t N>
constexpr std::span<const B, Size> part(std::span<const B, N> all) noexcept
{
    return all.template subspan<At, Size>();
}

template <std::size_t At, byte B, std::size_t N>
constexpr std::uint8_t byte_at(std::span<const B, N> all) noexcept
{
    return to_uint8(part<At, rfc8949::size_of_initial_byte>(all).front());
}

template <std::unsigned_integral U, std::size_t At, byte B, std::size_t N>
CBOR_ALWAYS_INLINE CBOR_FLATTEN constexpr U argument_after_the_head_at(std::span<const B, N> all) noexcept
{
    if constexpr (sizeof(U) == sizeof(std::uint8_t)) {
        return byte_at<At + rfc8949::size_of_initial_byte>(all);
    } else {
        std::array<B, sizeof(U)> in_network_byte_order{};
        std::ranges::copy(part<At + rfc8949::size_of_initial_byte, sizeof(U)>(all),
                          in_network_byte_order.begin());
        const U loaded = std::bit_cast<U>(in_network_byte_order);
        return std::endian::native == std::endian::little ? std::byteswap(loaded) : loaded;
    }
}

inline constexpr std::uint8_t bit_of_the_negative_major_type =
    initial_byte_of(major_type::negative_integer, 0);
inline constexpr std::uint8_t every_bit = std::numeric_limits<std::uint8_t>::max();
inline constexpr std::uint8_t bit_of_the_sign = std::uint8_t{1} << (rfc8949::bits_of_a_byte - 1);
inline constexpr std::uint8_t bits_of_a_bool = rfc8949::information_of_false ^ rfc8949::information_of_true;

template <schema_leaf T> constexpr std::uint8_t head_of() noexcept
{
    if constexpr (schema_null<T>)
        return to_uint8(data_item_of(nullptr).front());
    else if constexpr (schema_float16<T>)
        return to_uint8(head_in_native_width(major_type::simple_or_float, std::uint16_t{0}).front());
    else
        return to_uint8(data_item_of(type_on_the_wire_t<T>{}).front());
}

template <schema_leaf T> constexpr std::uint8_t mask_of_the_head_of() noexcept
{
    if constexpr (schema_signed<type_on_the_wire_t<T>>)
        return every_bit ^ bit_of_the_negative_major_type;
    else if constexpr (boolean<T>)
        return every_bit ^ bits_of_a_bool;
    else
        return every_bit;
}

template <byte B, std::size_t N> struct heads_are_compared {
    std::span<const B, N> all;
    template <class T, std::size_t At>
    constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        return (byte_at<At>(all) & mask_of_the_head_of<T>()) == head_of<T>();
    }
    template <std::array Heads, std::size_t At>
    constexpr bool operator()(heads_on_the_wire<Heads>, place_at<At>) const noexcept
    {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return ((byte_at<At + I>(all) == to_uint8(std::get<I>(Heads))) && ...);
        }(std::make_index_sequence<Heads.size()>{});
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) const noexcept
    {
        return true;
    }
};

template <class T, std::size_t At, byte B, std::size_t N>
constexpr void load(std::span<const B, N> all, T &value) noexcept;

template <duration_of_rfc9581 D, std::size_t At, byte B, std::size_t N>
constexpr seconds_and_fraction seconds_and_fraction_at(std::span<const B, N> all) noexcept
{
    seconds_and_fraction found{};
    load<std::int64_t, At>(all, found.seconds);
    if constexpr (has_a_fraction_on_the_wire<D>)
        found.fraction = std::int64_t{
            argument_after_the_head_at<std::uint32_t, At + place_of_the_fraction_behind_the_seconds<D>>(all)};
    return found;
}

template <byte B, std::size_t N> struct arguments_are_held_against_their_types {
    std::span<const B, N> all;
    template <class T, std::size_t At>
    constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        if constexpr (schema_signed<type_on_the_wire_t<T>>)
            return std::in_range<type_on_the_wire_t<T>>(
                argument_after_the_head_at<std::make_unsigned_t<type_on_the_wire_t<T>>, At>(all));
        else
            return true;
    }
    template <class D, std::size_t At>
    constexpr bool operator()(seconds_and_fraction_of_rfc9581<D>, place_at<At>) const noexcept
    {
        const seconds_and_fraction found = seconds_and_fraction_at<D, At>(all);
        return found.fraction <= greatest_fraction_of_a_second_of<D> &&
               found >= least_seconds_and_fraction_of<D> && found <= greatest_seconds_and_fraction_of<D>;
    }
    template <std::size_t At> constexpr bool operator()(days_of_a_date, place_at<At>) const noexcept
    {
        std::int32_t days{};
        load<std::int32_t, At>(all, days);
        return the_days_give_a_date(days);
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) const noexcept
    {
        return true;
    }
};

template <class Check> struct first_place_that_fails {
    Check check;
    std::size_t found = 0;
    template <class What, std::size_t At> constexpr bool operator()(What what, place_at<At> at) noexcept
    {
        found = At;
        return check(what, at);
    }
};

template <class T, std::size_t At, byte B, std::size_t N>
constexpr void load(std::span<const B, N> all, T &value) noexcept
{
    if constexpr (schema_enumeration<T>) {
        std::underlying_type_t<T> integer{};
        load<std::underlying_type_t<T>, At>(all, integer);
        value = T{integer};
    } else if constexpr (schema_unsigned<T>) {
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
    } else if constexpr (schema_float16<T>) {
        value = std::bit_cast<T>(argument_after_the_head_at<std::uint16_t, At>(all));
    } else if constexpr (is_a_tagged_item<T>) {
        load<content_of_t<T>, At + tag_head_of<T>.size()>(all, value.content);
    } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        std::int64_t seconds{};
        load<std::int64_t, At + tag_head_of<T>.size()>(all, seconds);
        value = T{std::chrono::seconds{seconds}};
    } else if constexpr (std::same_as<T, std::chrono::year_month_day>) {
        std::int32_t days{};
        load<std::int32_t, At + tag_head_of<T>.size()>(all, days);
        value = T{std::chrono::sys_days{std::chrono::days{saturating_days(days)}}};
    } else if constexpr (extended_time_or_duration<T>) {
        using D = typename duration_of_the_extended_type<T>::type;
        seconds_and_fraction found = seconds_and_fraction_at<D, At + place_of_the_seconds_of_rfc9581<T>>(all);
        found.fraction = std::min(found.fraction, greatest_fraction_of_a_second_of<D>);
        value = T{duration_of_seconds_and_fraction_in_range<D>(
            std::clamp(found, least_seconds_and_fraction_of<D>, greatest_seconds_and_fraction_of<D>))};
    } else if constexpr (boolean<T>) {
        value = (byte_at<At>(all) & bits_of_a_bool) != 0;
    } else if constexpr (schema_null<T>) {
        value = T{};
    } else if constexpr (typed_std_array<T>) {
        constexpr std::size_t size = std::tuple_size_v<T> * size_of_an_element<T>();
        copy_the_elements_from(std::span<const B>{part<At + heads_of<T>.size(), size>(all)},
                               std::span<typename T::value_type>{value});
    } else if constexpr (byte_string_of_fixed_size<T>) {
        constexpr std::size_t size = std::tuple_size_v<T>;
        const std::span<const B, size> content = part<At + heads_of<T>.size(), size>(all);
        if constexpr (size == 0) {
            std::ignore = content;
        } else if consteval {
            std::ranges::transform(content, value.begin(), cast_to<std::byte>);
        } else {
            std::ranges::copy(view_as<std::byte, B>(content).template first<size>(), value.begin());
        }
    } else if constexpr (is_a_std_array<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (load<typename T::value_type, At + offset_of_the_element<T, I>()>(all, std::get<I>(value)), ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        const auto load_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                load<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(all, member<I>(value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (load_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T> struct filled_in_one_piece {
    T item{};
};
template <class T> inline constexpr bool is_filled_in_one_piece = false;
template <class T> inline constexpr bool is_filled_in_one_piece<filled_in_one_piece<T>> = true;

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
template <class T, std::size_t I>
inline constexpr std::size_t place_in_the_object_of_member = [] {
    const std::ptrdiff_t bytes = std::meta::offset_of(public_members_of<T>[I]).bytes;
    if (!std::in_range<std::size_t>(bytes))
        throw std::logic_error("cbor: a member has a place before its object");
    return static_cast<std::size_t>(bytes);
}();

template <class M>
concept part_of_a_word =
    schema_unsigned<M> || schema_signed<M> || boolean<M> || floating_point<M> || schema_enumeration<M>;

inline constexpr std::size_t words_of_a_vector = 4;
inline constexpr std::size_t bytes_of_a_word = sizeof(std::uint64_t);

template <class T, std::size_t I>
inline constexpr bool member_lies_in_one_word =
    part_of_a_word<type_of_member<I, T>> && !std::meta::is_bit_field(public_members_of<T>[I]) &&
    place_in_the_object_of_member<T, I> % bytes_of_a_word + sizeof(type_of_member<I, T>) <= bytes_of_a_word;

template <class T, std::size_t... I>
constexpr bool every_member_lies_in_one_word(std::index_sequence<I...>) noexcept
{
    return (member_lies_in_one_word<T, I> && ...);
}

template <class T>
concept struct_of_whole_words =
    std::endian::native == std::endian::little && structure<T> && !lists_its_members<T> &&
    std::is_trivially_copyable_v<T> && sizeof(T) % bytes_of_a_word == 0 &&
    sizeof(T) / bytes_of_a_word >= words_of_a_vector &&
    every_member_lies_in_one_word<T>(std::make_index_sequence<count_of_members<T>>{});

template <part_of_a_word M> constexpr std::uint64_t bits_in_the_object_of(M value) noexcept
{
    if constexpr (schema_enumeration<M>)
        return bits_in_the_object_of(std::to_underlying(value));
    else if constexpr (boolean<M>)
        return value ? 1 : 0;
    else if constexpr (std::same_as<M, float>)
        return std::bit_cast<std::uint32_t>(value);
    else if constexpr (std::same_as<M, double>)
        return std::bit_cast<std::uint64_t>(value);
    else
        return static_cast<std::make_unsigned_t<M>>(value);
}

template <struct_of_whole_words T, std::size_t At, byte B, std::size_t N>
constexpr void load_in_one_piece(std::span<const B, N> all, T &value) noexcept
{
    if consteval {
        load<T, At>(all, value);
    } else {
        constexpr std::size_t words = sizeof(T) / bytes_of_a_word;
        const auto word = [&]<std::size_t W, std::size_t... I>(std::in_place_index_t<W>,
                                                               std::index_sequence<I...>) {
            const auto part = [&]<std::size_t J>(std::in_place_index_t<J>) -> std::uint64_t {
                if constexpr (place_in_the_object_of_member<T, J> / bytes_of_a_word == W) {
                    type_of_member<J, T> loaded{};
                    load<type_of_member<J, T>, At + offset_of_the_member<T, J>()>(all, loaded);
                    return bits_in_the_object_of(loaded)
                           << (rfc8949::bits_of_a_byte *
                               (place_in_the_object_of_member<T, J> % bytes_of_a_word));
                } else {
                    return 0;
                }
            };
            return (part(std::in_place_index<I>) | ... | std::uint64_t{0});
        };
        const std::array<std::uint64_t, words> made = [&]<std::size_t... W>(std::index_sequence<W...>) {
            return std::array<std::uint64_t, words>{
                word(std::in_place_index<W>, std::make_index_sequence<count_of_members<T>>{})...};
        }(std::make_index_sequence<words>{});
        constexpr std::size_t words_in_vectors = words / words_of_a_vector * words_of_a_vector;
        std::array<std::uint64_t, words> image;
        for (std::size_t first = 0; first < words_in_vectors; first += words_of_a_vector) {
            const std::simd::vec<std::uint64_t, words_of_a_vector> wide(
                [&](int i) { return element_at(made, first + static_cast<std::size_t>(i)); });
            std::simd::unchecked_store(wide,
                                       std::span{image}.subspan(first).template first<words_of_a_vector>());
        }
        std::ranges::copy(std::span{made}.subspan(words_in_vectors),
                          std::span{image}.subspan(words_in_vectors).begin());
        std::ranges::copy(std::as_bytes(std::span{image}),
                          std::as_writable_bytes(std::span<T, 1>{std::addressof(value), 1}).begin());
    }
}

template <class F, class Leaf>
concept takes_its_item_by_value = requires(F &each) {
    []<class R>(std::type_identity<std::function<R(Leaf)>>) {
    }(std::type_identity<decltype(std::function{each})>{});
};

template <class F, class Leaf>
using leaf_that_the_walk_fills =
    std::conditional_t<struct_of_whole_words<Leaf> && takes_its_item_by_value<F, Leaf>,
                       filled_in_one_piece<Leaf>, Leaf>;
#else
template <class F, class Leaf> using leaf_that_the_walk_fills = Leaf;
#endif

template <class T, byte B, std::size_t N>
CBOR_COLD constexpr decode_result find_the_error_of_the_layout(std::span<const B, N> all) noexcept
{
    first_place_that_fails<heads_are_compared<B, N>> heads{{all}};
    if (!visit_the_layout<T, 0>(heads))
        return {heads.found, errc::incorrect_type};
    first_place_that_fails<arguments_are_held_against_their_types<B, N>> arguments{{all}};
    visit_the_layout<T, 0>(arguments);
    return {arguments.found, errc::result_out_of_range};
}

template <std::size_t N> struct bits_of_a_layout {
    std::array<std::uint8_t, N> bits{};
    std::array<std::uint8_t, N> value{};
    bool an_argument_needs_its_own_check = false;
};

template <std::size_t N> struct layout_is_recorded {
    bits_of_a_layout<N> found{};
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place_at<At>) noexcept
    {
        std::get<At>(found.bits) = mask_of_the_head_of<T>();
        std::get<At>(found.value) = head_of<T>();
        if constexpr (schema_signed<type_on_the_wire_t<T>>)
            std::get<At + rfc8949::size_of_initial_byte>(found.bits) = bit_of_the_sign;
        return true;
    }
    template <std::array Heads, std::size_t At>
    constexpr bool operator()(heads_on_the_wire<Heads>, place_at<At>) noexcept
    {
        std::ranges::fill(std::span{found.bits}.template subspan<At, Heads.size()>(), every_bit);
        std::ranges::transform(Heads, std::span{found.value}.template subspan<At, Heads.size()>().begin(),
                               cast_to<std::uint8_t>);
        return true;
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) noexcept
    {
        found.an_argument_needs_its_own_check = true;
        return true;
    }
};

template <class T, std::size_t N>
inline constexpr bits_of_a_layout<N> bits_of_the_layout_of = [] {
    layout_is_recorded<N> recorded{};
    visit_the_layout<T, 0>(recorded);
    return recorded.found;
}();

inline constexpr std::size_t bytes_of_a_compared_word = sizeof(std::uint64_t);
inline constexpr std::size_t least_size_of_a_layout_that_is_compared_in_words = 12;
inline constexpr std::size_t largest_size_of_a_layout_that_is_compared_in_words = 16000;

template <std::size_t N, std::size_t W>
inline constexpr std::size_t place_of_the_compared_word =
    std::min(W * bytes_of_a_compared_word, N - bytes_of_a_compared_word);

template <std::size_t At, byte B, std::size_t N>
constexpr std::uint64_t word_at(std::span<const B, N> all) noexcept
{
    std::array<B, bytes_of_a_compared_word> bytes{};
    std::ranges::copy(part<At, bytes_of_a_compared_word>(all), bytes.begin());
    return std::bit_cast<std::uint64_t>(bytes);
}

template <class T, byte B, std::size_t N>
constexpr bool the_layout_is_the_one_of(std::span<const B, N> all) noexcept
{
    if constexpr (N >= least_size_of_a_layout_that_is_compared_in_words &&
                  N <= largest_size_of_a_layout_that_is_compared_in_words) {
        constexpr const bits_of_a_layout<N> &table = bits_of_the_layout_of<T, N>;
        const std::uint64_t differing = [&]<std::size_t... W>(std::index_sequence<W...>) {
            return (((word_at<place_of_the_compared_word<N, W>>(all) &
                      word_at<place_of_the_compared_word<N, W>>(std::span{table.bits})) ^
                     word_at<place_of_the_compared_word<N, W>>(std::span{table.value})) |
                    ...);
        }(std::make_index_sequence<(N + bytes_of_a_compared_word - 1) / bytes_of_a_compared_word>{});
        if constexpr (table.an_argument_needs_its_own_check) {
            arguments_are_held_against_their_types<B, N> arguments{all};
            return differing == 0 && visit_the_layout<T, 0>(arguments);
        } else {
            return differing == 0;
        }
    } else {
        heads_are_compared<B, N> heads{all};
        arguments_are_held_against_their_types<B, N> arguments{all};
        return visit_the_layout<T, 0>(heads) && visit_the_layout<T, 0>(arguments);
    }
}

template <byte B>
constexpr std::size_t place_in(std::span<const B> encoded,
                               std::type_identity_t<std::span<const B>> item) noexcept
{
    return static_cast<std::size_t>(std::ranges::distance(encoded.begin(), item.begin()));
}

template <bool types_are_checked, class T, byte B, std::size_t N, class Report>
constexpr bool the_fixed_part_has_the_layout_or_report(std::span<const B, N> all, std::span<const B> encoded,
                                                       Report &report) noexcept
{
    if constexpr (types_are_checked) {
        if (!the_layout_is_the_one_of<T>(all)) [[unlikely]] {
            if constexpr (Report::is_wanted) {
                const decode_result inside = find_the_error_of_the_layout<T>(all);
                report(inside.ec, place_in(encoded, all) + inside.offset);
            }
            return false;
        }
    }
    return true;
}

template <bool types_are_checked, class T, byte B, std::size_t N, class Report>
constexpr bool load_the_fixed_part(std::span<const B, N> all, T &value, std::span<const B> encoded,
                                   Report &report) noexcept
{
    if (!the_fixed_part_has_the_layout_or_report<types_are_checked, T>(all, encoded, report)) [[unlikely]]
        return false;
    load<T, 0>(all, value);
    return true;
}

template <bool types_are_checked, std::array Heads, std::size_t Size, byte B>
constexpr bool starts_with_the_heads(std::span<const B> part) noexcept
{
    if constexpr (types_are_checked)
        return heads_are_compared<B, Size>{part.template first<Size>()}(heads_on_the_wire<Heads>{},
                                                                        place_at<0>{});
    else
        return true;
}

template <bool types_are_checked, std::array Heads, std::size_t Size, byte B, class Report>
constexpr front_and_rest<B> split_at_the_part_that_starts_with_the_heads_or_report(cursor<B> at,
                                                                                   std::span<const B> encoded,
                                                                                   Report &report) noexcept
{
    const std::size_t place = place_in(encoded, at);
    front_and_rest<B> part = split_at_or_report_the_end(std::move(at), Size, encoded, report);
    if (!part.rest()) [[unlikely]]
        return {};
    if (!starts_with_the_heads<types_are_checked, Heads, Size>(part.front())) [[unlikely]] {
        report(errc::incorrect_type, place);
        return {};
    }
    return part;
}

template <bool types_are_checked, std::array Heads, byte B, class Report>
constexpr cursor<B> pass_the_heads_or_report(cursor<B> at, std::span<const B> encoded,
                                             Report &report) noexcept
{
    return split_at_the_part_that_starts_with_the_heads_or_report<types_are_checked, Heads, Heads.size()>(
               std::move(at), encoded, report)
        .rest();
}

template <bool types_are_checked, major_type Major, byte B, class Report>
constexpr cursor<B> read_a_count_of_four_bytes(cursor<B> at, std::uint32_t &count, std::span<const B> encoded,
                                               Report &report) noexcept
{
    const std::size_t place = place_in(encoded, at);
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size_of_an_offset, encoded, report);
    if (!item.rest()) [[unlikely]]
        return {};
    const std::span<const B, size_of_an_offset> all = item.front().template first<size_of_an_offset>();
    if constexpr (types_are_checked) {
        if (byte_at<0>(all) != initial_byte_before_a_count_of_four_bytes<Major>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    count = argument_after_the_head_at<std::uint32_t, 0>(all);
    return item.rest();
}

template <bool types_are_checked, major_type Major, std::size_t SizeOfOne, byte B, class Report>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B>
split_at_the_counted_items_or_report(cursor<B> at, std::uint32_t &count, std::span<const B> encoded,
                                     Report &report) noexcept
{
    cursor<B> after_the_head =
        read_a_count_of_four_bytes<types_are_checked, Major>(std::move(at), count, encoded, report);
    if (!after_the_head) [[unlikely]]
        return {};
    return split_at_the_items_or_report_the_end(std::move(after_the_head), count, SizeOfOne, encoded, report);
}

template <bool types_are_checked, class T, byte B, class Report>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B> read_the_jump_table_of(cursor<B> at, std::uint32_t &count,
                                                                      std::span<const B> encoded,
                                                                      Report &report) noexcept
{
    cursor<B> next =
        pass_the_heads_or_report<types_are_checked, head_of_an_array_of_two>(std::move(at), encoded, report);
    if (!next) [[unlikely]]
        return {};
    front_and_rest<B> table =
        split_at_the_counted_items_or_report<types_are_checked, major_type::array, size_of_an_offset>(
            std::move(next), count, encoded, report);
    if (!table.rest()) [[unlikely]]
        return {};
    next = table.rest();
    if constexpr (schema_set<T>) {
        next = pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(next), encoded, report);
        if (!next) [[unlikely]]
            return {};
    }
    const std::size_t place = place_in(encoded, next);
    std::uint32_t count_of_the_items = 0;
    next = read_a_count_of_four_bytes<types_are_checked, major_type_of_the_container<T>>(
        std::move(next), count_of_the_items, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if constexpr (types_are_checked) {
        if (count_of_the_items != count) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    return {table.front(), next};
}

template <bool types_are_checked, byte B, class Report>
constexpr bool the_entry_names_the_start_or_report(std::span<const B, size_of_an_offset> entry,
                                                   std::size_t start, std::span<const B> encoded,
                                                   Report &report) noexcept
{
    const bool has_the_head = !types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>();
    if (!has_the_head || argument_after_the_head_at<std::uint32_t, 0>(entry) != start) [[unlikely]] {
        report(errc::incorrect_type, place_in(encoded, entry));
        return false;
    }
    return true;
}

template <bool types_are_checked, byte B, class Report, class F>
constexpr cursor<B> read_each_item_of_the_jump_table(std::span<const B> table, cursor<B> next,
                                                     std::size_t remaining_at_the_start,
                                                     std::span<const B> encoded, Report &report, F read_one)
{
    for (const auto bytes : chunk<size_of_an_offset>(table)) {
        if (!the_entry_names_the_start_or_report<types_are_checked>(
                std::span<const B>{bytes}.template first<size_of_an_offset>(),
                remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
            return {};
        next = read_one(std::move(next));
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <class T, byte B> constexpr std::size_t alternative_of_the_tag_head(cursor<B> item) noexcept
{
    std::size_t selected = std::variant_size_v<T>;
    const auto compare_the_head = [&]<std::size_t I>(std::in_place_index_t<I>) {
        no_report quiet;
        if (pass_the_heads_or_report<true, tag_head_of<std::variant_alternative_t<I, T>>>(
                item, item.remaining_bytes(), quiet))
            selected = I;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (compare_the_head(std::in_place_index<I>), ...);
    }(std::make_index_sequence<std::variant_size_v<T>>{});
    return selected;
}

} // namespace cbor::detail

#endif
