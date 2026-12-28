// The write of each data item into a sink (RFC 8949, section 3.1).
// https://www.rfc-editor.org/rfc/rfc8949#section-3.1
#ifndef CBOR_DETAIL_WRITE_HPP
#define CBOR_DETAIL_WRITE_HPP

#include "floating_point.hpp"
#include "head_write.hpp"
#include "typed_array.hpp"
#include "utf8.hpp"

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
#include <vector>

namespace cbor::detail
{

template <byte B, class A> struct growing_sink {
    std::vector<B, A> &destination;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes)
    {
        if constexpr (std::same_as<std::ranges::range_value_t<R>, B>) {
            destination.append_range(bytes);
        } else {
            if consteval {
                destination.append_range(bytes | std::views::transform(cast_to<B>));
            } else {
                if constexpr (std::same_as<B, std::byte>)
                    destination.append_range(std::as_bytes(std::span{bytes}));
                else
                    destination.append_range(bytes | std::views::transform(cast_to<B>));
            }
        }
    }
    constexpr void put_head(const shortest_head &head) { put(head.used()); }
    constexpr std::span<B> room_for(std::size_t count)
    {
        const std::size_t size_before = destination.size();
        destination.resize(saturating_add(size_before, count));
        return std::span{destination}.subspan(size_before);
    }
};

inline constexpr std::size_t size_of_the_block_of_a_sink = 256;

template <byte B, class A> struct blocked_sink {
    std::vector<B, A> &destination;
    std::array<B, size_of_the_block_of_a_sink> block{};
    std::size_t held = 0;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    constexpr void flush()
    {
        destination.append_range(std::span{block}.first(held));
        held = 0;
    }
    CBOR_ALWAYS_INLINE constexpr void put_head(const head_in_two_words &head)
    {
        if (the_room_is_less_than(sizeof(std::uint64_t) + sizeof(std::byte), block.size(), held)) [[unlikely]]
            flush();
        const std::array<std::byte, sizeof(std::uint64_t)> first_eight = head.first_eight_bytes();
        const std::span<B> room = std::span{block}.subspan(held);
        copy_as(std::span<const std::byte>{first_eight}, room);
        room.subspan(first_eight.size()).front() = cast_to<B>(head.ninth_byte);
        held += head.size;
    }
    constexpr void put_head(const shortest_head &head)
    {
        if (the_room_is_less_than(head.bytes.size(), block.size(), held)) [[unlikely]]
            flush();
        copy_as(std::span<const std::byte>{head.bytes}, std::span{block}.subspan(held));
        held += head.size;
    }
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes)
    {
        const std::size_t count = std::ranges::size(bytes);
        if (the_room_is_less_than(count, block.size(), held)) [[unlikely]] {
            flush();
            if (count > block.size()) {
                growing_sink<B, A>{destination}.put(bytes);
                return;
            }
        }
        if constexpr (byte<std::ranges::range_value_t<R>>)
            copy_as(std::span<const std::ranges::range_value_t<R>>{bytes}, std::span{block}.subspan(held));
        else
            std::ranges::transform(bytes, std::span{block}.subspan(held).begin(), cast_to<B>);
        held += count;
    }
};

template <class V> struct size_that_comes_back_after_a_throw {
    V &destination;
    std::size_t size;
    bool is_kept = false;
    constexpr explicit size_that_comes_back_after_a_throw(V &container) noexcept
        : destination{container}, size{container.size()}
    {
    }
    size_that_comes_back_after_a_throw(const size_that_comes_back_after_a_throw &) = delete;
    size_that_comes_back_after_a_throw &operator=(const size_that_comes_back_after_a_throw &) = delete;
    constexpr ~size_that_comes_back_after_a_throw()
    {
        if (!is_kept) [[unlikely]]
            destination.resize(size);
    }
};

template <class R>
concept output_range_of_bytes =
    range_of_bytes<R> && std::ranges::sized_range<R> && std::ranges::borrowed_range<R> &&
    std::ranges::output_range<R, std::ranges::range_value_t<R>> &&
    !requires(std::remove_cvref_t<R> &range) { range.push_back(std::ranges::range_value_t<R>{}); };

template <byte B> struct fixed_sink {
    std::span<B> destination;
    std::size_t size = 0;
    bool is_too_small = false;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes) noexcept
    {
        if (is_too_small || the_room_is_less_than(std::ranges::size(bytes), destination.size(), size))
            [[unlikely]] {
            is_too_small = true;
            return;
        }
        std::ranges::transform(bytes, destination.subspan(size).begin(), cast_to<B>);
        size += std::ranges::size(bytes);
    }
    constexpr std::span<B> room_for(std::size_t count) noexcept
    {
        if (is_too_small || the_room_is_less_than(count, destination.size(), size)) [[unlikely]] {
            is_too_small = true;
            return {};
        }
        const std::span<B> room = destination.subspan(size, count);
        size += count;
        return room;
    }
    constexpr void put_head(const shortest_head &head) noexcept
    {
        if (is_too_small || the_room_is_less_than(head.bytes.size(), destination.size(), size)) [[unlikely]] {
            put(head.used());
            return;
        }
        std::ranges::transform(head.bytes, destination.subspan(size).begin(), cast_to<B>);
        size += head.size;
    }
};

template <class S> constexpr void throw_for_a_wrong_value_in(const S &sink)
{
    const char *const what = sink.has_invalid_utf8              ? text_is_not_utf8
                             : sink.has_a_date_that_is_no_date  ? date_is_not_valid
                             : sink.has_a_variant_with_no_value ? variant_holds_no_value
                                                                : nullptr;
    if (what != nullptr) [[unlikely]]
        throw_invalid_argument(what);
}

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
