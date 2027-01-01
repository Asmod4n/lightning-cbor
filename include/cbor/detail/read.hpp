// The read of integers, simple values, tuples, sets, maps and tagged items (RFC 8949, sections 3.1, 3.3
// and 3.4). A read fills a value from a source of items: the bytes of a message, or a text in the diagnostic
// notation (cursor_of_a_text.hpp). https://www.rfc-editor.org/rfc/rfc8949#section-3.1
#ifndef CBOR_DETAIL_READ_HPP
#define CBOR_DETAIL_READ_HPP

#include "access.hpp"
#include "allocator.hpp"
#include "least_size.hpp"
#include "skip.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
{

template <source_of_items S, unsigned_integer T>
CBOR_ALWAYS_INLINE constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return {};
    value = static_cast<T>(found.argument);
    return next;
}

template <signed_integer T>
constexpr bool the_head_gives_the_signed_integer(const head &found, T &value) noexcept
{
    if (!takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return false;
    value = found.major == major_type::negative_integer
                ? static_cast<T>(static_cast<std::int64_t>(~found.argument))
                : static_cast<T>(found.argument);
    return true;
}

template <source_of_items S, signed_integer T>
CBOR_ALWAYS_INLINE constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !the_head_gives_the_signed_integer(found, value)) [[unlikely]]
        return {};
    return next;
}

template <source_of_items S, enumeration T>
constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    if constexpr (enumeration_that_names_a_tag<T>)
        at = read_the_tag(std::move(at), tag_of_the_enumeration<T>());
    std::underlying_type_t<T> number{};
    S next = read(std::move(at), number);
    if (!next) [[unlikely]]
        return {};
    value = T{number};
    return next;
}

template <source_of_items S, boolean T>
constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = found.information == rfc8949::information_of_true;
    return next;
}

template <source_of_items S, null T>
constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = nullptr;
    return next;
}

template <source_of_items S, undefined T>
constexpr S read(S at, T &) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    return next;
}

template <source_of_items S, simple T>
constexpr S read(S at, T &value) noexcept(noexcept(read_head(at, std::declval<head &>())))
{
    head found{};
    S next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    fills_a_simple_value::with(value, saturating_cast<std::uint8_t>(found.argument));
    return next;
}

template <byte B, byte To>
constexpr cursor<B> read(cursor<B> at, cbor::data_item<To> &value CBOR_CAPTURED_BY(at)) noexcept
{
    const std::span<const B> bytes = at.remaining_bytes();
    no_report report;
    cursor<B> next = skip_data_items(std::move(at), 1, bytes, report);
    if (!next) [[unlikely]]
        return {};
    fills_a_data_item::with(value, view_as<To>(bytes.first(bytes.size() - next.remaining())));
    return next;
}

template <byte B, type_with_tags_of_its_own T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    no_report report;
    return read_or_report(std::move(at), value, std::span<const B>{}, report);
}

template <byte B, byte_string_of_fixed_size T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found)) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest()) [[unlikely]]
        return {};
    copy_as<std::byte, B>(content.front().template first<std::tuple_size_v<T>>(), value);
    return content.rest();
}

template <byte B, span_that_is_written T> constexpr cursor<B> read(cursor<B>, T &)
{
    static_assert(
        false, "cbor: a std::span of elements is written and is not read: the bytes of a typed array are not "
               "aligned and an array of items has no storage; read into a std::vector");
    return {};
}

template <source_of_items S, optional_item T> constexpr S read(S at, T &value)
{
    if (is_at_null(at)) {
        value.reset();
        std::nullptr_t null{};
        return read(std::move(at), null);
    }
    return read(std::move(at), value_to_fill(value));
}

template <byte B, tuple_of_items T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        std::ignore = ((next = read(std::move(next), std::get<I>(value)), bool{next}) && ...);
    }(std::make_index_sequence<std::tuple_size_v<T>>{});
    return next;
}

template <byte B> constexpr cursor<B> read_the_head_of_the_array_of_a_set(cursor<B> at, head &found)
{
    cursor<B> next = read_head(std::move(at), found);
    if (next && found.major == major_type::tag) {
        if (found.argument != tag_of_a_set) [[unlikely]]
            return {};
        next = read_head(std::move(next), found);
    }
    if (!next || found.major != major_type::array) [[unlikely]]
        return {};
    return next;
}

template <source_of_items S, set T>
[[gnu::always_inline]] constexpr S read_an_element_into_the_set(S at, T &value)
{
    auto key = value_with_the_allocator_of<typename T::key_type>(value);
    S next = read(std::move(at), key);
    if (!next) [[unlikely]]
        return {};
    if (!value.insert(std::move(key)).second) [[unlikely]]
        return {};
    return next;
}

template <byte B, set T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_the_head_of_the_array_of_a_set(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(found.argument, least_size_on_the_wire<typename T::key_type>(),
                                              next.remaining())) [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
        next = read_an_element_into_the_set(std::move(next), value);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <source_of_items S, map T>
[[gnu::always_inline]] constexpr S read_the_value_of_the_key(S at, T &value, typename T::key_type &&key)
{
    const auto [place, inserted] = value.try_emplace(std::move(key));
    if (!inserted) [[unlikely]]
        return {};
    give_the_allocator_to_the_element(value, place->second);
    return read(std::move(at), place->second);
}

template <byte B, map T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(found.argument,
                                              least_size_on_the_wire<typename T::key_type>() +
                                                  least_size_on_the_wire<typename T::mapped_type>(),
                                              next.remaining())) [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
        auto key = value_with_the_allocator_of<typename T::key_type>(value);
        next = read(std::move(next), key);
        if (!next) [[unlikely]]
            return {};
        next = read_the_value_of_the_key(std::move(next), value, std::move(key));
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, class T, tag_of_the_type Tag>
constexpr cursor<B> read(cursor<B> at, basic_tagged_item<T, Tag> &value)
{
    return read(read_the_tag(std::move(at), Tag), value.content);
}

template <structure T, source_of_items S, class Report>
constexpr S read_structure(S at, T &value, typename S::whole encoded, Report &report);

template <source_of_items S, structure T> constexpr S read(S at, T &value)
{
    no_report report;
    return read_structure(std::move(at), value, typename S::whole{}, report);
}

template <byte B, class... Ts, class Report>
constexpr cursor<B> read_the_alternative_that_the_head_selects(cursor<B> at, std::variant<Ts...> &value,
                                                               std::span<const B> encoded, Report &report);

} // namespace cbor::detail

#endif
