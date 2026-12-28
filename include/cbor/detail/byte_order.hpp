// The change of the byte order of many elements with vectors, for elements of one size.
#ifndef CBOR_DETAIL_BYTE_ORDER_HPP
#define CBOR_DETAIL_BYTE_ORDER_HPP

#include "schema_load.hpp"
#include "schema_store.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
#include <simd>
#endif
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)

inline constexpr std::size_t bytes_of_the_widest_vector = 64;
inline constexpr std::size_t least_count_of_elements_of_a_byte_shuffle = 4;

template <class T> constexpr bool every_value_is_a_run_of_bytes_in_memory() noexcept;

template <class T, std::size_t... I>
constexpr bool every_member_is_a_run_of_bytes_in_memory(std::index_sequence<I...>) noexcept
{
    return ((every_value_is_a_run_of_bytes_in_memory<type_of_member<I, T>>() &&
             !std::meta::is_bit_field(public_members_of<T>[I])) &&
            ...);
}

template <class T> constexpr bool every_value_is_a_run_of_bytes_in_memory() noexcept
{
    if constexpr (schema_leaf<T>)
        return true;
    else if constexpr (std::same_as<T, std::chrono::sys_seconds>)
        return sizeof(T) == sizeof(std::int64_t);
    else if constexpr (is_a_std_array<T>)
        return std::tuple_size_v<T> > 0 &&
               sizeof(T) == std::tuple_size_v<T> * sizeof(typename T::value_type) &&
               (typed_std_array<T> || byte_string_of_fixed_size<T> ||
                every_value_is_a_run_of_bytes_in_memory<typename T::value_type>());
    else if constexpr (schema_struct_of_fixed_size<T>)
        return !lists_its_members<T> && std::is_trivially_copyable_v<T> &&
               every_member_is_a_run_of_bytes_in_memory<T>(std::make_index_sequence<count_of_members<T>>{});
    else
        return false;
}

template <class E>
concept element_of_a_byte_shuffle =
    std::endian::native == std::endian::little && schema_struct_of_fixed_size<E> &&
    every_value_is_a_run_of_bytes_in_memory<E>() && sizeof(E) <= bytes_of_the_widest_vector &&
    encoded_size_of<E>() <= bytes_of_the_widest_vector;

inline constexpr std::uint8_t no_byte_of_memory = 0xff;

using table_of_a_byte_shuffle = std::array<std::uint8_t, bytes_of_the_widest_vector>;

struct tables_of_a_byte_shuffle {
    table_of_a_byte_shuffle frame{};
    table_of_a_byte_shuffle from_which_byte_of_memory{};
    table_of_a_byte_shuffle sign_from_which_byte_of_memory{};
    table_of_a_byte_shuffle change_for_a_negative{};
    table_of_a_byte_shuffle from_which_byte_of_the_wire{};
    table_of_a_byte_shuffle head_from_which_byte_of_the_wire{};
    table_of_a_byte_shuffle bits_that_memory_keeps{};
    table_of_a_byte_shuffle bits_that_every_value_has{};
    table_of_a_byte_shuffle value_of_those_bits{};
    bool has_a_signed_integer = false;

    constexpr void copy_a_byte_between(std::size_t place_on_the_wire, std::size_t place_in_memory)
    {
        element_at(frame, place_on_the_wire) = 0;
        element_at(from_which_byte_of_memory, place_on_the_wire) = static_cast<std::uint8_t>(place_in_memory);
        element_at(from_which_byte_of_the_wire, place_in_memory) =
            static_cast<std::uint8_t>(place_on_the_wire);
        element_at(bits_that_memory_keeps, place_in_memory) = every_bit;
        element_at(bits_that_every_value_has, place_on_the_wire) = 0;
        element_at(value_of_those_bits, place_on_the_wire) = 0;
    }
};

template <class T>
constexpr void fill_the_tables_of_a_byte_shuffle(tables_of_a_byte_shuffle &tables,
                                                 std::size_t place_on_the_wire, std::size_t place_in_memory)
{
    if constexpr (schema_enumeration<T>) {
        fill_the_tables_of_a_byte_shuffle<std::underlying_type_t<T>>(tables, place_on_the_wire,
                                                                     place_in_memory);
    } else if constexpr (schema_null<T>) {
    } else if constexpr (boolean<T>) {
        tables.copy_a_byte_between(place_on_the_wire, place_in_memory);
        element_at(tables.frame, place_on_the_wire) = head_of<T>();
        element_at(tables.bits_that_memory_keeps, place_in_memory) = bits_of_a_bool;
        element_at(tables.bits_that_every_value_has, place_on_the_wire) = mask_of_the_head_of<T>();
        element_at(tables.value_of_those_bits, place_on_the_wire) = head_of<T>();
    } else if constexpr (element_of_a_typed_array<T>) {
        const std::size_t most_significant = place_in_memory + sizeof(T) - 1;
        const std::size_t place_of_the_argument = place_on_the_wire + rfc8949::size_of_initial_byte;
        for (std::size_t k = 0; k < sizeof(T); ++k)
            tables.copy_a_byte_between(place_of_the_argument + k, most_significant - k);
        if constexpr (schema_signed<T>) {
            tables.has_a_signed_integer = true;
            element_at(tables.frame, place_on_the_wire) = head_of<T>();
            element_at(tables.change_for_a_negative, place_on_the_wire) = bit_of_the_negative_major_type;
            element_at(tables.sign_from_which_byte_of_memory, place_on_the_wire) =
                static_cast<std::uint8_t>(most_significant);
            element_at(tables.bits_that_every_value_has, place_on_the_wire) = mask_of_the_head_of<T>();
            element_at(tables.value_of_those_bits, place_on_the_wire) = head_of<T>();
            element_at(tables.bits_that_every_value_has, place_of_the_argument) = bit_of_the_sign;
            for (std::size_t k = 0; k < sizeof(T); ++k) {
                element_at(tables.change_for_a_negative, place_of_the_argument + k) = every_bit;
                element_at(tables.sign_from_which_byte_of_memory, place_of_the_argument + k) =
                    static_cast<std::uint8_t>(most_significant);
                element_at(tables.head_from_which_byte_of_the_wire, place_in_memory + k) =
                    static_cast<std::uint8_t>(place_on_the_wire);
            }
        }
    } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        fill_the_tables_of_a_byte_shuffle<std::int64_t>(tables, place_on_the_wire + tag_head_of<T>.size(),
                                                        place_in_memory);
    } else if constexpr (typed_std_array<T> || byte_string_of_fixed_size<T>) {
        for (std::size_t k = 0; k < sizeof(T); ++k)
            tables.copy_a_byte_between(place_on_the_wire + heads_of<T>.size() + k, place_in_memory + k);
    } else if constexpr (is_a_std_array<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (fill_the_tables_of_a_byte_shuffle<typename T::value_type>(
                 tables, place_on_the_wire + offset_of_the_element<T, I>(),
                 place_in_memory + I * sizeof(typename T::value_type)),
             ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (fill_the_tables_of_a_byte_shuffle<type_of_member<I, T>>(
                 tables, place_on_the_wire + offset_of_the_member<T, I>(),
                 place_in_memory + place_in_the_object_of_member<T, I>),
             ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <element_of_a_byte_shuffle E>
inline constexpr tables_of_a_byte_shuffle tables_of_the_byte_shuffle_of = [] {
    tables_of_a_byte_shuffle tables{};
    tables.from_which_byte_of_memory.fill(no_byte_of_memory);
    tables.sign_from_which_byte_of_memory.fill(no_byte_of_memory);
    tables.from_which_byte_of_the_wire.fill(no_byte_of_memory);
    tables.head_from_which_byte_of_the_wire.fill(no_byte_of_memory);
    std::ranges::transform(encoded(E{}), tables.frame.begin(), cast_to<std::uint8_t>);
    std::ranges::fill(std::span{tables.bits_that_every_value_has}.first(encoded_size_of<E>()), every_bit);
    std::ranges::copy(std::span{tables.frame}.first(encoded_size_of<E>()),
                      tables.value_of_those_bits.begin());
    fill_the_tables_of_a_byte_shuffle<E>(tables, 0, 0);
    return tables;
}();

inline constexpr unsigned bits_above_the_bit_of_the_negative_major_type =
    rfc8949::bits_of_a_byte - 1 - rfc8949::bits_of_additional_information;

inline constexpr std::size_t bytes_of_a_vector_of_the_target = std::simd::vec<std::int8_t>::size();
inline constexpr std::size_t least_bytes_of_a_vector_of_a_byte_shuffle = 16;
inline constexpr unsigned bits_below_the_sign_bit_of_a_byte = rfc8949::bits_of_a_byte - 1;
inline constexpr bool the_target_has_vectors_for_a_byte_shuffle =
    bytes_of_a_vector_of_the_target >= least_bytes_of_a_vector_of_a_byte_shuffle &&
    bytes_of_the_widest_vector % bytes_of_a_vector_of_the_target == 0;

template <std::size_t L> using vector_of_signed_bytes = std::simd::vec<std::int8_t, static_cast<int>(L)>;
template <std::size_t L> using vector_of_unsigned_bytes = std::simd::vec<std::uint8_t, static_cast<int>(L)>;

template <std::size_t L>
CBOR_ALWAYS_INLINE inline vector_of_signed_bytes<L>
vector_of_the_bytes(std::span<const std::byte, L> from) noexcept
{
    std::array<std::byte, L> bytes;
    std::copy(from.begin(), from.end(), bytes.begin());
    return std::bit_cast<vector_of_signed_bytes<L>>(bytes);
}

template <std::size_t L>
CBOR_ALWAYS_INLINE inline void copy_a_vector_to_the_bytes(std::span<std::byte, L> to,
                                                          const vector_of_signed_bytes<L> &from) noexcept
{
    std::array<std::int8_t, L> bytes;
    std::simd::unchecked_store(from, bytes);
    const std::span<const std::byte, L> stored = std::as_bytes(std::span{bytes});
    std::copy(stored.begin(), stored.end(), to.begin());
}

template <std::size_t L, std::size_t At>
CBOR_ALWAYS_INLINE inline vector_of_signed_bytes<L>
vector_of_a_table(const table_of_a_byte_shuffle &table) noexcept
{
    return vector_of_the_bytes<L>(std::as_bytes(std::span{table}.template subspan<At, L>()));
}

template <class E, table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table>
constexpr std::uint8_t source_of_the_byte_at(std::size_t place_in_the_destination) noexcept
{
    if (place_in_the_destination >= bytes_of_the_widest_vector)
        return no_byte_of_memory;
    return (tables_of_the_byte_shuffle_of<E>.*Table)[place_in_the_destination];
}

template <class E, std::size_t L, std::size_t Piece, std::size_t Window,
          table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table>
inline constexpr bool the_piece_takes_a_byte_of_the_window = [] {
    for (std::size_t i = 0; i < L; ++i) {
        const std::uint8_t from = source_of_the_byte_at<E, Table>(Piece * L + i);
        if (from != no_byte_of_memory && from / L == Window)
            return true;
    }
    return false;
}();

template <class E, std::size_t L>
inline constexpr std::size_t bytes_that_a_byte_shuffle_loads = (sizeof(E) + L - 1) / L * L;
template <class E, std::size_t L>
inline constexpr std::size_t bytes_that_a_byte_shuffle_stores = (encoded_size_of<E>() + L - 1) / L * L;

template <class E, std::size_t L, std::size_t Piece, table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table,
          std::size_t Size>
CBOR_ALWAYS_INLINE inline void take_the_bytes_of_the_windows(vector_of_signed_bytes<L> &piece,
                                                             std::span<const std::byte, Size> memory) noexcept
{
    using V = vector_of_signed_bytes<L>;
    const auto take = [&]<std::size_t Window> CBOR_ALWAYS_INLINE(std::in_place_index_t<Window>) {
        if constexpr (the_piece_takes_a_byte_of_the_window<E, L, Piece, Window, Table>) {
            V window = vector_of_the_bytes<L>(memory.template subspan<Window * L, L>());
            if constexpr (Table == &tables_of_a_byte_shuffle::sign_from_which_byte_of_memory)
                window = window >> bits_below_the_sign_bit_of_a_byte;
            piece |= std::simd::permute(window, [](int i) consteval {
                const std::uint8_t from =
                    source_of_the_byte_at<E, Table>(Piece * L + static_cast<std::size_t>(i));
                return from != no_byte_of_memory && from / L == Window ? static_cast<int>(from % L)
                                                                       : std::simd::zero_element;
            });
        }
    };
    [&]<std::size_t... Window> CBOR_ALWAYS_INLINE(std::index_sequence<Window...>) {
        (take(std::in_place_index<Window>), ...);
    }(std::make_index_sequence<Size / L>{});
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline void shuffle_the_bytes_of_one_element(
    std::span<std::byte, bytes_that_a_byte_shuffle_stores<E, L>> out,
    std::span<const std::byte, bytes_that_a_byte_shuffle_loads<E, L>> memory) noexcept
{
    using V = vector_of_signed_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    const auto put = [&]<std::size_t Piece> CBOR_ALWAYS_INLINE(std::in_place_index_t<Piece>) {
        V piece = vector_of_a_table<L, Piece * L>(tables.frame);
        take_the_bytes_of_the_windows<E, L, Piece, &tables_of_a_byte_shuffle::from_which_byte_of_memory>(
            piece, memory);
        if constexpr (tables.has_a_signed_integer) {
            V negative{};
            take_the_bytes_of_the_windows<E, L, Piece,
                                          &tables_of_a_byte_shuffle::sign_from_which_byte_of_memory>(negative,
                                                                                                     memory);
            piece ^= negative & vector_of_a_table<L, Piece * L>(tables.change_for_a_negative);
        }
        copy_a_vector_to_the_bytes<L>(out.template subspan<Piece * L, L>(), piece);
    };
    [&]<std::size_t... Piece> CBOR_ALWAYS_INLINE(std::index_sequence<Piece...>) {
        (put(std::in_place_index<Piece>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_stores<E, L> / L>{});
}

template <std::size_t Bytes, std::size_t Step>
constexpr std::size_t count_of_whole_runs_in(std::size_t size) noexcept
{
    return size >= Bytes ? (size - Bytes) / Step + 1 : 0;
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline std::size_t
shuffle_the_elements_that_lie_whole(std::span<std::byte> room, std::span<const E> elements) noexcept
{
    constexpr std::size_t size_of_one = encoded_size_of<E>();
    constexpr std::size_t bytes_of_a_load = bytes_that_a_byte_shuffle_loads<E, L>;
    constexpr std::size_t bytes_of_a_store = bytes_that_a_byte_shuffle_stores<E, L>;
    const std::span<const std::byte> memory = std::as_bytes(elements);
    const std::size_t count = std::min(count_of_whole_runs_in<bytes_of_a_load, sizeof(E)>(memory.size()),
                                       count_of_whole_runs_in<bytes_of_a_store, size_of_one>(room.size()));
    for (std::size_t i = 0; i < count; ++i)
        shuffle_the_bytes_of_one_element<E, L>(
            room.subspan(i * size_of_one).template first<bytes_of_a_store>(),
            memory.subspan(i * sizeof(E)).template first<bytes_of_a_load>());
    return count;
}

template <element_of_a_byte_shuffle E>
CBOR_FLATTEN std::size_t shuffle_the_first_elements(std::span<std::byte> room,
                                                    std::span<const E> elements) noexcept
{
    if constexpr (the_target_has_vectors_for_a_byte_shuffle)
        return shuffle_the_elements_that_lie_whole<E, bytes_of_a_vector_of_the_target>(room, elements);
    else
        return 0;
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline bool
the_wire_has_the_layout_of(std::span<const std::byte, bytes_that_a_byte_shuffle_stores<E, L>> wire) noexcept
{
    using V = vector_of_signed_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    V differing(std::int8_t{0});
    const auto compare = [&]<std::size_t Window> CBOR_ALWAYS_INLINE(std::in_place_index_t<Window>) {
        const V window = vector_of_the_bytes<L>(wire.template subspan<Window * L, L>());
        differing |= (window & vector_of_a_table<L, Window * L>(tables.bits_that_every_value_has)) ^
                     vector_of_a_table<L, Window * L>(tables.value_of_those_bits);
    };
    [&]<std::size_t... Window> CBOR_ALWAYS_INLINE(std::index_sequence<Window...>) {
        (compare(std::in_place_index<Window>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_stores<E, L> / L>{});
    return std::simd::none_of(differing != V(std::int8_t{0}));
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline void shuffle_the_bytes_into_one_element(
    std::span<std::byte, bytes_that_a_byte_shuffle_loads<E, L>> memory,
    std::span<const std::byte, bytes_that_a_byte_shuffle_stores<E, L>> wire) noexcept
{
    using V = vector_of_signed_bytes<L>;
    using U = vector_of_unsigned_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    const auto put = [&]<std::size_t Piece> CBOR_ALWAYS_INLINE(std::in_place_index_t<Piece>) {
        V piece(std::int8_t{0});
        take_the_bytes_of_the_windows<E, L, Piece, &tables_of_a_byte_shuffle::from_which_byte_of_the_wire>(
            piece, wire);
        piece &= vector_of_a_table<L, Piece * L>(tables.bits_that_memory_keeps);
        if constexpr (tables.has_a_signed_integer) {
            V heads(std::int8_t{0});
            take_the_bytes_of_the_windows<E, L, Piece,
                                          &tables_of_a_byte_shuffle::head_from_which_byte_of_the_wire>(heads,
                                                                                                       wire);
            const V moved =
                std::bit_cast<V>(std::bit_cast<U>(heads) << bits_above_the_bit_of_the_negative_major_type);
            piece ^= moved >> bits_below_the_sign_bit_of_a_byte;
        }
        copy_a_vector_to_the_bytes<L>(memory.template subspan<Piece * L, L>(), piece);
    };
    [&]<std::size_t... Piece> CBOR_ALWAYS_INLINE(std::index_sequence<Piece...>) {
        (put(std::in_place_index<Piece>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_loads<E, L> / L>{});
}

template <bool types_are_checked, class E, std::size_t L>
CBOR_ALWAYS_INLINE inline std::size_t
load_the_elements_that_lie_whole(std::span<E> elements, std::span<const std::byte> wire) noexcept
{
    constexpr std::size_t size_of_one = encoded_size_of<E>();
    constexpr std::size_t bytes_in_memory = bytes_that_a_byte_shuffle_loads<E, L>;
    constexpr std::size_t bytes_on_the_wire = bytes_that_a_byte_shuffle_stores<E, L>;
    const std::span<std::byte> memory = std::as_writable_bytes(elements);
    const std::size_t count = std::min(count_of_whole_runs_in<bytes_in_memory, sizeof(E)>(memory.size()),
                                       count_of_whole_runs_in<bytes_on_the_wire, size_of_one>(wire.size()));
    for (std::size_t i = 0; i < count; ++i) {
        const auto of_the_element = wire.subspan(i * size_of_one).template first<bytes_on_the_wire>();
        if constexpr (types_are_checked) {
            if (!the_wire_has_the_layout_of<E, L>(of_the_element)) [[unlikely]]
                return i;
        }
        shuffle_the_bytes_into_one_element<E, L>(
            memory.subspan(i * sizeof(E)).template first<bytes_in_memory>(), of_the_element);
    }
    return count;
}

template <bool types_are_checked, element_of_a_byte_shuffle E>
CBOR_FLATTEN std::size_t load_the_first_elements(std::span<E> elements,
                                                 std::span<const std::byte> wire) noexcept
{
    if constexpr (the_target_has_vectors_for_a_byte_shuffle)
        return load_the_elements_that_lie_whole<types_are_checked, E, bytes_of_a_vector_of_the_target>(
            elements, wire);
    else
        return 0;
}
#endif

} // namespace cbor::detail

#endif
