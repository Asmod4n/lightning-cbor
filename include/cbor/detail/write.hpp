// The write of each data item into a sink (RFC 8949, section 3.1).
// https://www.rfc-editor.org/rfc/rfc8949#section-3.1
#ifndef CBOR_DETAIL_WRITE_HPP
#define CBOR_DETAIL_WRITE_HPP

#include "equivalence_of_keys.hpp"
#include "floating_point.hpp"
#include "head_write.hpp"
#include "sink.hpp"
#include "typed_array.hpp"
#include "utf8.hpp"

#include <bit>
#include <concepts>
#include <cstdint>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

template <class S, scalar T> constexpr void append(S &sink, const T &value)
{
    if constexpr (unsigned_integer<T>) {
        sink.put_head(head_in_shortest_form(major_type::unsigned_integer, value));
    } else if constexpr (signed_integer<T>) {
        using argument = std::make_unsigned_t<T>;
        const bool is_negative = value < 0;
        sink.put_head(
            head_in_shortest_form(is_negative ? major_type::negative_integer : major_type::unsigned_integer,
                                  static_cast<argument>(is_negative ? ~static_cast<std::uint64_t>(value)
                                                                    : static_cast<std::uint64_t>(value))));
    } else if constexpr (std::same_as<T, double>) {
        sink.put_head(float_in_shortest_form(std::bit_cast<std::uint64_t>(value)));
    } else if constexpr (std::same_as<T, float>) {
        sink.put_head(float_in_shortest_form(
            bits_in_a_wider_format(std::bit_cast<std::uint32_t>(value), binary32, binary64)));
    } else if constexpr (simple<T>) {
        sink.put_head(head_in_shortest_form(major_type::simple_or_float, value.number()));
    } else {
        sink.put(data_item_of(value));
    }
}

template <class S, byte B> constexpr void append(S &sink, const cbor::data_item<B> &value)
{
    const std::span<const B> bytes{value};
    no_report report;
    const cursor<B> end = skip_data_items(start_at(bytes), 1, bytes, report);
    if (!end || end.remaining() != 0) [[unlikely]] {
        sink.has_an_item_that_is_not_well_formed = true;
        return;
    }
    sink.put(bytes);
}

template <class S, enumeration T> constexpr void append(S &sink, const T &value)
{
    append_the_tag(sink, tag_of_the_enumeration<T>());
    append(sink, std::to_underlying(value));
}

template <class S, byte_string_of_fixed_size T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::byte_string, std::tuple_size_v<T>).used());
    sink.put(value);
}

template <class S, deque_or_list_of_numbers T> constexpr void append(S &sink, const T &value)
{
    using E = std::ranges::range_value_t<T>;
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_a_typed_array<E>()));
    sink.put_head(head_in_shortest_form(major_type::byte_string, value.size() * sizeof(E)));
    for (const E element : value)
        sink.put(little_endian_bytes_of(element));
}

template <class S, contiguous_numbers T> constexpr void append(S &sink, const T &value)
{
    using E = std::ranges::range_value_t<T>;
    const std::span<const E> elements{value};
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_a_typed_array<E>()));
    sink.put_head(head_in_shortest_form(major_type::byte_string, elements.size_bytes()));
    put_the_elements(sink, elements);
}

template <class S, class T>
    requires array_of_items<T> || span_of_items<T>
constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::array, value.size()).used());
    for (const auto &element : value)
        append(sink, element);
}

template <class S, optional_item T> constexpr void append(S &sink, const T &value)
{
    if (value)
        append(sink, *value);
    else
        append(sink, nullptr);
}

template <class S, tuple_of_items T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::array, std::tuple_size_v<T>).used());
    std::apply([&](const auto &...element) { (append(sink, element), ...); }, value);
}

template <class S, set T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::tag, tag_of_a_set).used());
    sink.put(head_in_shortest_form(major_type::array, value.size()).used());
    for (const auto &element : value)
        append(sink, element);
}

template <class S, structure T> constexpr void append(S &sink, const T &value);

template <class S, class T, tag_of_the_type Tag>
constexpr void append(S &sink, const basic_tagged_item<T, Tag> &value)
{
    append_the_tag(sink, Tag);
    append(sink, value.content);
}

template <class S, map T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::map, value.size()).used());
    for (const auto &[key, mapped] : value) {
        append(sink, key);
        append(sink, mapped);
    }
}

} // namespace cbor::detail

#endif
