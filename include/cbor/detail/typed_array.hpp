// The typed arrays of numbers (RFC 8746, section 2).
// https://www.rfc-editor.org/rfc/rfc8746#section-2
#ifndef CBOR_DETAIL_TYPED_ARRAY_HPP
#define CBOR_DETAIL_TYPED_ARRAY_HPP

#include "floating_point.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <tuple>
#include <utility>

namespace cbor::detail
{

template <std::ranges::range R, byte B>
constexpr void fill_each_element_from_little_endian(std::span<const B> content, R &elements) noexcept
{
    using E = std::ranges::range_value_t<R>;
    std::ignore = every_element_passes_with_its_bytes<sizeof(E)>(
        elements, content, [](E &element, std::span<const B, sizeof(E)> bytes) {
            element = from_little_endian<E>(bytes);
            return true;
        });
}

template <class S, std::ranges::range R>
constexpr void put_each_element_in_little_endian(S &sink, const R &elements)
{
    for (const std::ranges::range_value_t<R> element : elements)
        sink.put(little_endian_bytes_of(element));
}

template <element_of_a_typed_array E, byte B>
constexpr void copy_the_elements_from(std::span<const B> content, std::span<E> elements) noexcept
{
    const auto one_by_one = [&] { fill_each_element_from_little_endian(content, elements); };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            std::ranges::copy(view_as<std::byte>(content.first(elements.size_bytes())),
                              std::as_writable_bytes(elements).begin());
        else
            one_by_one();
    }
}

template <class S, element_of_a_typed_array E>
constexpr void put_the_elements(S &sink, std::span<const E> elements)
{
    const auto one_by_one = [&] { put_each_element_in_little_endian(sink, elements); };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            sink.put(std::as_bytes(elements));
        else
            one_by_one();
    }
}

inline constexpr std::uint8_t tag_of_a_clamped_uint8_array = 68;

template <number_of_a_typed_array E> constexpr std::uint8_t tag_of_a_big_endian_typed_array() noexcept
{
    return static_cast<std::uint8_t>(tag_of_a_typed_array<E>() & ~(1U << place_of_the_field_e));
}

template <number_of_a_typed_array E, byte B>
constexpr E from_big_endian(std::span<const B, sizeof(E)> bytes) noexcept
{
    std::array<B, sizeof(E)> reversed{};
    std::ranges::reverse_copy(bytes, reversed.begin());
    return from_little_endian<E>(std::span<const B, sizeof(E)>{reversed});
}

enum class order_of_a_typed_array : std::uint8_t { none, little_endian, big_endian };

template <number_of_a_typed_array E>
constexpr order_of_a_typed_array order_that_the_tag_states(std::uint64_t tag) noexcept
{
    if (tag == tag_of_a_typed_array<E>() ||
        (std::same_as<E, std::uint8_t> && tag == tag_of_a_clamped_uint8_array))
        return order_of_a_typed_array::little_endian;
    if (sizeof(E) > 1 && tag == tag_of_a_big_endian_typed_array<E>())
        return order_of_a_typed_array::big_endian;
    return order_of_a_typed_array::none;
}

template <number_of_a_typed_array E, byte B>
constexpr front_and_rest<B> split_at_the_elements_that_the_tag_states(cursor<B> after_the_tag,
                                                                      order_of_a_typed_array order)
{
    head of_the_bytes{};
    const cursor<B> after_the_head = read_head(std::move(after_the_tag), of_the_bytes);
    const front_and_rest<B> content = split_at(after_the_head, of_the_bytes.argument);
    if (order == order_of_a_typed_array::none || !content.rest() ||
        of_the_bytes.major != major_type::byte_string ||
        !the_bytes_hold_whole_elements<E>(content.front().size())) [[unlikely]]
        return {};
    return content;
}

template <number_of_a_typed_array E, byte B>
constexpr E element_in_the_order(order_of_a_typed_array order, std::span<const B, sizeof(E)> bytes) noexcept
{
    return order == order_of_a_typed_array::little_endian ? from_little_endian<E>(bytes)
                                                          : from_big_endian<E>(bytes);
}

template <number_of_a_typed_array E, byte B>
constexpr void fill_the_elements_in_the_order(std::span<const B> content, std::span<E> elements,
                                              order_of_a_typed_array order) noexcept
{
    if (order == order_of_a_typed_array::little_endian) [[likely]] {
        copy_the_elements_from(content, elements);
    } else {
        std::ignore = every_element_passes_with_its_bytes<sizeof(E)>(
            elements, content, [](E &element, std::span<const B, sizeof(E)> bytes) {
                element = from_big_endian<E>(bytes);
                return true;
            });
    }
}

template <source_of_items S, class T>
    requires array_of_items<T> || typed_array_that_is_read<T>
constexpr S read_the_elements_of_an_array(S next, T &value, typename S::count_of_items count)
{
    const auto reads = [&next, &value](auto &element) {
        give_the_allocator_to_the_element(value, element);
        next = read(std::move(next), element);
        return bool{next};
    };
    if constexpr (is_a_deque_or_a_list<T>) {
        value.clear();
        while (goes_to_another_item(next, count))
            if (!reads(value.emplace_back())) [[unlikely]]
                return {};
    } else if constexpr (is_a_std_array<T> || knows_the_count_of_items<S>) {
        if constexpr (is_a_vector<T>)
            value.resize(static_cast<std::size_t>(count.left));
        std::size_t index = 0;
        for (auto &element : value) {
            next = behind_the_separator_before(index++, std::move(next));
            if (!reads(element)) [[unlikely]]
                return {};
        }
        next = behind_the_end_of_an_array_of(index, std::move(next));
    } else {
        std::size_t count_of_read_elements = 0;
        while (goes_to_another_item(next, count)) {
            if (count_of_read_elements == value.size())
                value.emplace_back();
            if (!reads(element_at(value, count_of_read_elements))) [[unlikely]]
                return {};
            ++count_of_read_elements;
        }
        value.resize(count_of_read_elements);
    }
    return next;
}

template <byte B, class T>
    requires array_of_items<T> || typed_array_that_is_read<T>
constexpr cursor<B> read(cursor<B> at, T &value)
{
    using E = std::ranges::range_value_t<T>;
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || (array_of_items<T> && found.major != major_type::array)) [[unlikely]]
        return {};
    if (found.major == major_type::array) {
        if constexpr (is_a_std_array<T>) {
            if (found.argument != value.size()) [[unlikely]]
                return {};
        } else if (the_count_is_more_than_the_bytes_hold(found.argument, least_size_on_the_wire<E>(),
                                                         next.remaining())) [[unlikely]] {
            return {};
        }
        return read_the_elements_of_an_array(std::move(next), value, {found.argument});
    }
    if constexpr (array_of_items<T>) {
        return {};
    } else {
        if (found.major != major_type::tag) [[unlikely]]
            return {};
        const order_of_a_typed_array order = order_that_the_tag_states<E>(found.argument);
        front_and_rest<B> content = split_at_the_elements_that_the_tag_states<E>(std::move(next), order);
        if (!content.rest()) [[unlikely]]
            return {};
        if constexpr (is_a_std_array<T>) {
            if (content.front().size() != std::span<const E>{value}.size_bytes()) [[unlikely]]
                return {};
            fill_the_elements_in_the_order(content.front(), std::span<E>{value}, order);
        } else if constexpr (is_a_vector<T>) {
            value.resize(content.front().size() / sizeof(E));
            fill_the_elements_in_the_order(content.front(), std::span<E>{value}, order);
        } else {
            value.clear();
            for (auto bytes : chunk<sizeof(E)>(content.front()))
                value.push_back(
                    element_in_the_order<E, B>(order, std::span<const B>{bytes}.template first<sizeof(E)>()));
        }
        return content.rest();
    }
}

} // namespace cbor::detail

#endif
