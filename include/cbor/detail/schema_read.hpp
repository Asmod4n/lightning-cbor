// The read of the items of a type of cbor::schema.
#ifndef CBOR_DETAIL_SCHEMA_READ_HPP
#define CBOR_DETAIL_SCHEMA_READ_HPP

#include "access.hpp"
#include "byte_order.hpp"
#include "schema_load.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
{

template <bool types_are_checked, byte B, class T, class Report>
    requires has_a_fixed_size<T>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!item.rest() || !load_the_fixed_part<types_are_checked>(item.front().template first<size>(), value,
                                                                encoded, report)) [[unlikely]]
        return {};
    return item.rest();
}

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
template <bool types_are_checked, byte B, class T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, filled_in_one_piece<T> &value, std::span<const B> encoded,
                                Report &report) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!item.rest() || !the_fixed_part_has_the_layout_or_report<types_are_checked, T>(
                            item.front().template first<size>(), encoded, report)) [[unlikely]]
        return {};
    load_in_one_piece<T, 0>(item.front().template first<size>(), value.item);
    return item.rest();
}
#endif

template <bool types_are_checked, byte B, string T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    std::uint32_t length = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type_of<T>, size_of_an_element<T>()>(
            std::move(at), length, encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
#if defined(CBOR_CHECKS_UTF8)
    if constexpr (types_are_checked && is_a_checked_text_string<T>) {
        if (!is_valid_utf8(content.front())) [[unlikely]] {
            report(errc::invalid_utf8, place_in(encoded, content.front()) - size_of_an_offset);
            return {};
        }
    }
#endif
    assign_string(value, content.front());
    return content.rest();
}

template <bool types_are_checked, byte B, class T, class Report>
    requires(is_a_vector<T> || is_a_deque_or_a_list<T>) && has_a_fixed_size<std::ranges::range_value_t<T>> &&
            (!std::same_as<std::ranges::range_value_t<T>, std::byte>) &&
            (!element_of_a_typed_array<std::ranges::range_value_t<T>>)
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_an_element<T>();
    std::uint32_t count = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type::array, size>(std::move(at), count,
                                                                                         encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
    value.resize(count);
    const auto each_is_loaded = [&](auto &&elements, std::span<const B> bytes_of_the_elements) {
        return every_element_passes_with_its_bytes<size>(
            elements, bytes_of_the_elements,
            [&](std::ranges::range_value_t<T> &element, std::span<const B, size> bytes) {
                return load_the_fixed_part<types_are_checked>(bytes, element, encoded, report);
            });
    };
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
    if constexpr (is_a_vector<T> && element_of_a_byte_shuffle<std::ranges::range_value_t<T>>) {
        if !consteval {
            if (count >= least_count_of_elements_of_a_byte_shuffle) {
                const std::size_t count_of_the_loaded = load_the_first_elements<types_are_checked>(
                    std::span<std::ranges::range_value_t<T>>{value}, std::as_bytes(content.front()));
                return each_is_loaded(
                           std::span<std::ranges::range_value_t<T>>{value}.subspan(count_of_the_loaded),
                           content.front().subspan(count_of_the_loaded * size))
                           ? content.rest()
                           : cursor<B>{};
            }
        }
    }
#endif
    return each_is_loaded(value, content.front()) ? content.rest() : cursor<B>{};
}

template <bool types_are_checked, byte B, class T, class Report>
    requires typed_vector<T> && (!is_a_span_of_const<T>)
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using E = typename T::value_type;
    const std::size_t place = place_in(encoded, at);
    cursor<B> after_the_tag =
        pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(at), encoded, report);
    if (!after_the_tag) [[unlikely]]
        return {};
    std::uint32_t length = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type::byte_string, sizeof(std::byte)>(
            std::move(after_the_tag), length, encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
    const std::uint32_t count = length >> shift_of_a_typed_array<E>;
    if constexpr (types_are_checked) {
        if (!the_bytes_hold_whole_elements<E>(length)) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    if constexpr (is_a_vector<T>) {
        value.resize(count);
        copy_the_elements_from(content.front(), std::span<E>{value});
    } else if constexpr (!std::ranges::random_access_range<T>) {
        value.resize(count);
        fill_each_element_from_little_endian(content.front(), value);
    } else {
        value.clear();
        std::array<E, count_of_elements_in_a_block_of_a_typed_array> block;
        const std::span<const B> of_whole_elements =
            content.front().first(saturating_mul(std::size_t{count}, sizeof(E)));
        for (auto bytes_of_a_block :
             chunk<count_of_elements_in_a_block_of_a_typed_array * sizeof(E)>(of_whole_elements)) {
            const std::span<E> elements_of_the_block =
                std::span<E>{block}.first(bytes_of_a_block.size() / sizeof(E));
            copy_the_elements_from(std::span<const B>{bytes_of_a_block}, elements_of_the_block);
            value.append_range(elements_of_the_block);
        }
    }
    return content.rest();
}

template <bool types_are_checked, byte B, class T, class Report>
    requires is_a_span_of_const<T> && (!byte_string<T>)
constexpr cursor<B> read_schema(cursor<B>, T &, std::span<const B>, Report &)
{
    static_assert(
        false, "cbor: a std::span of elements is written and is not read: the bytes of a typed array are not "
               "aligned and an array of items has no storage; read into a std::vector");
    return {};
}

template <bool types_are_checked, byte B, sequence_of_dynamic_elements T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    const std::size_t remaining_at_the_start = at.remaining();
    const std::size_t place = place_in(encoded, at);
    std::uint32_t count = 0;
    const front_and_rest<B> table =
        read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
    if (!table.rest()) [[unlikely]]
        return {};
    if constexpr (!is_a_std_array<T>) {
        if (the_count_is_more_than_the_bytes_hold(
                count, least_size_of_a_dynamic_element<std::ranges::range_value_t<T>>(),
                table.rest().remaining())) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        value.resize(count);
    } else {
        if (count != std::tuple_size_v<T>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    return read_each_item_of_the_jump_table<types_are_checked>(
        table.front(), table.rest(), remaining_at_the_start, encoded, report,
        [&, element = value.begin()](cursor<B> next) mutable {
            auto &one = *element;
            std::ranges::advance(element, 1);
            return read_schema<types_are_checked>(std::move(next), one, encoded, report);
        });
}

template <bool types_are_checked, byte B, class T, tag_of_the_type Tag, class Report>
    requires(!has_a_fixed_size<T>)
constexpr cursor<B> read_schema(cursor<B> at, basic_tagged_item<T, Tag> &value, std::span<const B> encoded,
                                Report &report)
{
    cursor<B> content = pass_the_heads_or_report<types_are_checked, tag_head_of<basic_tagged_item<T, Tag>>>(
        std::move(at), encoded, report);
    if (!content) [[unlikely]]
        return {};
    return read_schema<types_are_checked>(std::move(content), value.content, encoded, report);
}

template <bool types_are_checked, byte B, class T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::optional<T> &value, std::span<const B> encoded,
                                Report &report)
{
    if (at.starts_with(initial_byte_of_null)) {
        value.reset();
        return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
    }
    return read_schema<types_are_checked>(std::move(at), value.emplace(), encoded, report);
}

template <bool types_are_checked, byte B, class... Ts, class Report, class F>
constexpr cursor<B> read_the_selected_alternative(std::type_identity<std::variant<Ts...>>, cursor<B> at,
                                                  std::span<const B> encoded, Report &report,
                                                  const F &read_alternative)
{
    const std::size_t place = place_in(encoded, at);
    if constexpr (is_a_variant_selected_by_its_tags<std::variant<Ts...>>) {
        static_assert(the_tags_of_the_alternatives_differ<Ts...>(),
                      "cbor: the tag selects the alternative of a std::variant, so no two alternatives have "
                      "one tag number");
        const std::size_t selected = alternative_of_the_tag_head<std::variant<Ts...>>(at);
        if (selected == sizeof...(Ts)) [[unlikely]] {
            if (at.remaining() < size_of_the_longest_tag_head<Ts...>)
                report(errc::unexpected_end, encoded.size());
            else
                report(errc::incorrect_type, place);
            return {};
        }
        return call_at_the_index<cursor<B>>(selected, std::index_sequence_for<Ts...>{}, read_alternative, at);
    } else {
        front_and_rest<B> heads =
            split_at_or_report_the_end(std::move(at), size_of_the_heads_of_a_variant, encoded, report);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::span<const B, size_of_the_heads_of_a_variant> all =
            heads.front().template first<size_of_the_heads_of_a_variant>();
        if constexpr (types_are_checked) {
            const heads_are_compared<B, size_of_the_heads_of_a_variant> heads_are{all};
            if (!heads_are(heads_on_the_wire<head_of_an_array_of_two>{}, place_at<0>{}) ||
                !heads_are(std::type_identity<std::uint8_t>{}, place_at<place_of_the_index_of_a_variant>{}))
                [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        const std::size_t index =
            argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(all);
        if (index >= sizeof...(Ts)) [[unlikely]] {
            report(errc::result_out_of_range, place + place_of_the_index_of_a_variant);
            return {};
        }
        return call_at_the_index<cursor<B>>(index, std::index_sequence_for<Ts...>{}, read_alternative,
                                            heads.rest());
    }
}

template <bool types_are_checked, byte B, class... Ts, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::variant<Ts...> &value, std::span<const B> encoded,
                                Report &report)
{
    return read_the_selected_alternative<types_are_checked>(
        std::type_identity<std::variant<Ts...>>{}, std::move(at), encoded, report,
        [&]<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
            if constexpr (is_a_variant_selected_by_its_tags<std::variant<Ts...>>)
                return read_schema<types_are_checked>(std::move(item), alternative_to_fill<I>(value), encoded,
                                                      report);
            else
                return read_schema<types_are_checked>(std::move(item), value.template emplace<I>(), encoded,
                                                      report);
        });
}

template <bool types_are_checked, byte B, schema_set T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using element_type = typename T::key_type;
    value.clear();
    std::uint32_t count = 0;
    if constexpr (set_of_fixed_elements<T>) {
        constexpr std::size_t size = size_of_an_element<T>();
        cursor<B> after_the_tag =
            pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(at), encoded, report);
        if (!after_the_tag) [[unlikely]]
            return {};
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<types_are_checked, major_type::array, size>(
                std::move(after_the_tag), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        for (const auto bytes : chunk<size>(content.front())) {
            const auto of_the_element = std::span<const B>{bytes}.template first<size>();
            element_type element{};
            if (!load_the_fixed_part<types_are_checked>(of_the_element, element, encoded, report) ||
                !the_key_is_new_or_report(value.insert(std::move(element)).second,
                                          place_in(encoded, of_the_element), report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const std::size_t remaining_at_the_start = at.remaining();
        const front_and_rest<B> table =
            read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        return read_each_item_of_the_jump_table<types_are_checked>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report,
            [&](cursor<B> next) -> cursor<B> {
                const std::size_t place_of_the_element = place_in(encoded, next);
                auto element = value_with_the_allocator_of<element_type>(value);
                next = read_schema<types_are_checked>(std::move(next), element, encoded, report);
                if (!next || !the_key_is_new_or_report(value.insert(std::move(element)).second,
                                                       place_of_the_element, report)) [[unlikely]]
                    return {};
                return next;
            });
    }
}

template <bool types_are_checked, byte B, map T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using key_type = typename T::key_type;
    using mapped_type = typename T::mapped_type;
    value.clear();
    std::uint32_t count = 0;
    if constexpr (map_of_fixed_pairs<T>) {
        constexpr std::size_t size_of_a_pair = size_of_an_element<T>();
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<types_are_checked, major_type::map, size_of_a_pair>(
                std::move(at), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        for (const auto bytes : chunk<size_of_a_pair>(content.front())) {
            const auto pair = std::span<const B>{bytes}.template first<size_of_a_pair>();
            key_type key{};
            if (!load_the_fixed_part<types_are_checked>(pair.template first<encoded_size_of<key_type>()>(),
                                                        key, encoded, report)) [[unlikely]]
                return {};
            const auto [position, is_new] = value.try_emplace(std::move(key));
            if (!the_key_is_new_or_report(is_new, place_in(encoded, pair), report) ||
                !load_the_fixed_part<types_are_checked>(pair.template last<encoded_size_of<mapped_type>()>(),
                                                        position->second, encoded, report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const std::size_t remaining_at_the_start = at.remaining();
        const front_and_rest<B> table =
            read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        return read_each_item_of_the_jump_table<types_are_checked>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report,
            [&](cursor<B> next) -> cursor<B> {
                const std::size_t place_of_the_key = place_in(encoded, next);
                auto key = value_with_the_allocator_of<key_type>(value);
                next = read_schema<types_are_checked>(std::move(next), key, encoded, report);
                if (!next) [[unlikely]]
                    return {};
                const auto [position, is_new] = value.try_emplace(std::move(key));
                if (!the_key_is_new_or_report(is_new, place_of_the_key, report)) [[unlikely]]
                    return {};
                return read_schema<types_are_checked>(std::move(next), position->second, encoded, report);
            });
    }
}

template <bool types_are_checked, byte B, tuple_in_order T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    cursor<B> next = pass_the_heads_or_report<types_are_checked, heads_of<T>>(std::move(at), encoded, report);
    if (!next) [[unlikely]]
        return {};
    const auto the_element_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
        return bool{next};
    };
    const bool every_element_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_element_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_element_is_read) [[unlikely]]
        return {};
    return next;
}

template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_the_fixed_part<T>();
    const std::size_t remaining_at_the_start = at.remaining();
    front_and_rest<B> fixed = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!fixed.rest()) [[unlikely]]
        return {};
    const std::span<const B, size> all = fixed.front().template first<size>();
    if (!load_the_fixed_part<types_are_checked>(all, value, encoded, report)) [[unlikely]]
        return {};
    cursor<B> next = fixed.rest();
    const auto the_member_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (has_a_fixed_size<type_of_member<I, T>>) {
            return true;
        } else {
            if (!the_entry_names_the_start_or_report<false>(
                    part<offset_of_the_member<T, I>(), size_of_an_offset>(all),
                    remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
                return false;
            next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
            return bool{next};
        }
    };
    const bool every_member_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_member_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_member_is_read) [[unlikely]]
        return {};
    return next;
}

template <bool types_are_checked, byte B, schema_struct_of_fixed_size T>
constexpr decode_result decode_the_item_of_fixed_size(std::span<const B> bytes, T &value) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at(start_at(bytes), size);
    if (!item.rest()) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    const std::span<const B, size> all = item.front().template first<size>();
    if (types_are_checked && !the_layout_is_the_one_of<T>(all)) [[unlikely]] {
        value = T{};
        return find_the_error_of_the_layout<T>(all);
    }
    load<T, 0>(all, value);
    return {size, errc{}};
}

template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T>
constexpr decode_result decode_schema_from(std::span<const B> bytes, T &value)
{
    no_report quiet;
    const cursor<B> end = read_schema<types_are_checked>(start_at(bytes), value, bytes, quiet);
    if (!end) [[unlikely]] {
        value = T{};
        report_of_the_error report;
        std::ignore = read_schema<types_are_checked>(start_at(bytes), value, bytes, report);
        value = T{};
        return report.found;
    }
    return {place_in(bytes, end), errc{}};
}

} // namespace cbor::detail

#endif
