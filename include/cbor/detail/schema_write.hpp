// The size of the encoding and the write of the items of a type of cbor::schema.
#ifndef CBOR_DETAIL_SCHEMA_WRITE_HPP
#define CBOR_DETAIL_SCHEMA_WRITE_HPP

#include "access.hpp"
#include "byte_order.hpp"
#include "schema_store.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <class T> constexpr std::uint64_t size_of_the_encoding(const T &value) noexcept;

template <class T>
constexpr std::uint64_t size_of_the_element_in(const std::ranges::range_value_t<T> &element) noexcept
{
    if constexpr (map<T>)
        return saturating_add(size_of_the_encoding(element.first), size_of_the_encoding(element.second));
    else
        return size_of_the_encoding(element);
}

template <class T> constexpr std::uint64_t size_of_the_encoding(const T &value) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return encoded_size_of<T>();
    } else if constexpr (is_a_tagged_item<T>) {
        return saturating_add(std::uint64_t{tag_head_of<T>.size()}, size_of_the_encoding(value.content));
    } else if constexpr (tuple_in_order<T>) {
        std::uint64_t sum = heads_of<T>.size();
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((sum = saturating_add(sum, size_of_the_encoding(member<I>(value)))), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return sum;
    } else if constexpr (structure<T>) {
        std::uint64_t sum = size_of_the_fixed_part<T>();
        const auto add_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>)
                sum = saturating_add(sum, size_of_the_encoding(member<I>(value)));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (add_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return sum;
    } else if constexpr (is_an_optional<T>) {
        return value ? size_of_the_encoding(*value) : std::uint64_t{rfc8949::size_of_initial_byte};
    } else if constexpr (is_a_variant<T>) {
        const auto of_the_alternative = call_at_the_index<std::uint64_t>(
            value.index(), std::make_index_sequence<std::variant_size_v<T>>{},
            [&]<std::size_t I>(std::in_place_index_t<I>) {
                return size_of_the_encoding(*std::get_if<I>(&value));
            });
        if constexpr (is_a_variant_selected_by_its_tags<T>)
            return of_the_alternative;
        else
            return saturating_add(std::uint64_t{size_of_the_heads_of_a_variant}, of_the_alternative);
    } else if constexpr (container_of_elements_of_one_size<T>) {
        return saturating_add(
            std::uint64_t{size_of_the_heads_before_the_elements<T>},
            saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_element<T>()}));
    } else {
        return std::ranges::fold_left(value, size_before_the_first_element_of(value),
                                      [](std::uint64_t sum, const auto &element) {
                                          return saturating_add(sum, size_of_the_element_in<T>(element));
                                      });
    }
}

template <class S>
concept sink_that_gives_room = requires(S &sink, std::size_t count) {
    { sink.room_for(count) } -> std::same_as<std::span<std::byte>>;
};

template <class S, unsigned_integer T>
constexpr void put_the_head_in_native_width_into(S &sink, major_type major, T argument)
{
    constexpr std::size_t size = rfc8949::size_of_initial_byte + sizeof(T);
    if constexpr (sink_that_gives_room<S>) {
        const std::span<std::byte> room = sink.room_for(size);
        if (room.size() == size) [[likely]]
            put_the_head_in_native_width(room.template first<size>(), major, argument);
    } else {
        sink.put(head_in_native_width(major, argument));
    }
}

template <class S, class T> constexpr void put_schema(S &sink, const T &value)
{
    if constexpr (has_a_fixed_size<T>) {
        constexpr std::size_t size = encoded_size_of<T>();
        if constexpr (sink_that_gives_room<S>) {
            const std::span<std::byte> room = sink.room_for(size);
            if (room.size() == size) [[likely]]
                store<T, 0>(room.template first<size>(), value);
        } else {
            sink.put(encoded(value));
        }
    } else if constexpr (string<T>) {
#if defined(CBOR_CHECKS_UTF8)
        if constexpr (is_a_checked_text_string<T>) {
            if (!is_valid_utf8(value)) [[unlikely]]
                sink.has_invalid_utf8 = true;
        }
#endif
        put_the_head_in_native_width_into(sink, major_type_of<T>,
                                          saturating_cast<std::uint32_t>(value.size()));
        sink.put(value);
    } else if constexpr (is_a_tagged_item<T>) {
        sink.put(tag_head_of<T>);
        put_schema(sink, value.content);
    } else if constexpr (tuple_in_order<T>) {
        sink.put(heads_of<T>);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (put_schema(sink, member<I>(value)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        const auto store_the_fixed_part = [&](std::span<std::byte, size> fixed) {
            store<T, 0>(fixed, value);
            std::uint64_t offset = size;
            const auto store_the_entry = [&]<std::size_t I>(std::in_place_index_t<I>) {
                if constexpr (!has_a_fixed_size<type_of_member<I, T>>) {
                    put_the_head_in_native_width(
                        fixed.template subspan<offset_of_the_member<T, I>(), size_of_an_offset>(),
                        major_type::unsigned_integer, saturating_cast<std::uint32_t>(offset));
                    offset = saturating_add(offset, size_of_the_encoding(member<I>(value)));
                }
            };
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (store_the_entry(std::in_place_index<I>), ...);
            }(std::make_index_sequence<count_of_members<T>>{});
        };
        const auto put_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>)
                put_schema(sink, member<I>(value));
        };
        std::span<std::byte> room;
        if constexpr (sink_that_gives_room<S>)
            room = sink.room_for(size);
        if (room.size() == size) [[likely]] {
            store_the_fixed_part(room.template first<size>());
        } else {
            std::array<std::byte, size> fixed{};
            store_the_fixed_part(std::span{fixed});
            sink.put(fixed);
        }
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (put_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (is_an_optional<T>) {
        if (value)
            put_schema(sink, *value);
        else
            sink.put(data_item_of(nullptr));
    } else if constexpr (is_a_variant<T>) {
        if (value.valueless_by_exception()) [[unlikely]] {
            sink.has_a_variant_with_no_value = true;
            return;
        }
        if constexpr (!is_a_variant_selected_by_its_tags<T>) {
            sink.put(head_of_an_array_of_two);
            put_the_head_in_native_width_into(sink, major_type::unsigned_integer,
                                              saturating_cast<std::uint8_t>(value.index()));
        }
        call_at_the_index(
            value.index(), std::make_index_sequence<std::variant_size_v<T>>{},
            [&]<std::size_t I>(std::in_place_index_t<I>) { put_schema(sink, *std::get_if<I>(&value)); });
    } else if constexpr (typed_vector<T>) {
        using E = typename T::value_type;
        sink.put(tag_head_of<T>);
        put_the_head_in_native_width_into(sink, major_type::byte_string,
                                          saturating_cast<std::uint32_t>(saturating_mul(
                                              std::uint64_t{value.size()}, std::uint64_t{sizeof(E)})));
        if constexpr (!is_a_deque_or_a_list<T>) {
            put_the_elements(sink, std::span<const E>{value});
        } else if constexpr (!std::ranges::random_access_range<T>) {
            put_each_element_in_little_endian(sink, value);
        } else {
            std::array<E, count_of_elements_in_a_block_of_a_typed_array> block;
            for (auto elements_of_a_block : chunk<count_of_elements_in_a_block_of_a_typed_array>(value)) {
                const auto end_of_the_copied = std::ranges::copy(elements_of_a_block, block.begin()).out;
                const auto count_of_the_copied =
                    static_cast<std::size_t>(std::ranges::distance(block.begin(), end_of_the_copied));
                put_the_elements(sink, std::span<const E>{block}.first(count_of_the_copied));
            }
        }
    } else {
        const std::uint32_t count = saturating_cast<std::uint32_t>(value.size());
        if constexpr (!container_of_elements_of_one_size<T>) {
            sink.put(head_of_an_array_of_two);
            put_the_head_in_native_width_into(sink, major_type::array, count);
            std::uint64_t offset = size_before_the_first_element_of(value);
            for (const auto &element : value) {
                put_the_head_in_native_width_into(sink, major_type::unsigned_integer,
                                                  saturating_cast<std::uint32_t>(offset));
                offset = saturating_add(offset, size_of_the_element_in<T>(element));
            }
        }
        if constexpr (schema_set<T>)
            sink.put(tag_head_of<T>);
        put_the_head_in_native_width_into(sink, major_type_of_the_container<T>, count);
        if constexpr (map<T>) {
            for (const auto &[key, mapped] : value) {
                put_schema(sink, key);
                put_schema(sink, mapped);
            }
        } else if constexpr (is_a_sequence_of_any_count<T> && container_of_elements_of_one_size<T> &&
                             sink_that_gives_room<S>) {
            using E = std::ranges::range_value_t<T>;
            constexpr std::size_t size_of_one = size_of_an_element<T>();
            const std::span<std::byte> room = sink.room_for(saturating_mul(value.size(), size_of_one));
            const auto store_each = [](std::span<std::byte> rest, const auto &elements) {
                for (const E &element : elements) {
                    if (rest.size() < size_of_one) [[unlikely]]
                        return;
                    store<E, 0>(rest.template first<size_of_one>(), element);
                    rest = rest.subspan(size_of_one);
                }
            };
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
            if constexpr (std::ranges::contiguous_range<T> && element_of_a_byte_shuffle<E>) {
                if !consteval {
                    if (value.size() >= least_count_of_elements_of_a_byte_shuffle) {
                        const std::size_t count_of_the_shuffled =
                            shuffle_the_first_elements(room, std::span<const E>{value});
                        store_each(room.subspan(count_of_the_shuffled * size_of_one),
                                   std::span<const E>{value}.subspan(count_of_the_shuffled));
                        return;
                    }
                }
            }
#endif
            store_each(room, value);
        } else {
            for (const auto &element : value)
                put_schema(sink, element);
        }
    }
}

template <class T> constexpr void throw_a_length_error_unless_a_uint32_counts_the_bytes_of(const T &value)
{
    if (!std::in_range<std::uint32_t>(size_of_the_encoding(value))) [[unlikely]]
        throw_length_error(message_is_too_large);
}

} // namespace cbor::detail

#endif
