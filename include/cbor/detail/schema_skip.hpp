// The check and the skip of the items of a type of cbor::schema that nothing reads.
#ifndef CBOR_DETAIL_SCHEMA_SKIP_HPP
#define CBOR_DETAIL_SCHEMA_SKIP_HPP

#include "access.hpp"
#include "schema_load.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <byte B>
constexpr std::span<const B> bytes_from(std::span<const B> item, std::uint64_t offset) noexcept
{
    return split_at(start_at(item), offset).rest().remaining_bytes();
}

template <std::size_t SizeOfTheHeads, std::size_t SizeOfOne>
constexpr std::uint64_t place_of_the_element(std::uint64_t count_before) noexcept
{
    constexpr std::size_t greatest_size = std::size_t{1} << 31U;
    static_assert(SizeOfTheHeads < greatest_size && SizeOfOne < greatest_size);
    return std::uint64_t{SizeOfTheHeads} + count_before * std::uint64_t{SizeOfOne};
}

template <class T, byte B> constexpr cursor<B> skip_schema(cursor<B> at) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return split_at(std::move(at), encoded_size_of<T>()).rest();
    } else if constexpr (is_a_tagged_item<T>) {
        return skip_schema<content_of_t<T>>(split_at(std::move(at), tag_head_of<T>.size()).rest());
    } else if constexpr (is_an_optional<T>) {
        if (at.starts_with(initial_byte_of_null))
            return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
        return skip_schema<typename T::value_type>(std::move(at));
    } else if constexpr (is_a_variant<T>) {
        std::size_t index = 0;
        if constexpr (is_a_variant_selected_by_its_tags<T>) {
            index = alternative_of_the_tag_head<T>(at);
        } else {
            front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads_of_a_variant);
            if (!heads.rest()) [[unlikely]]
                return {};
            index = argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(
                heads.front().template first<size_of_the_heads_of_a_variant>());
            at = heads.rest();
        }
        return call_at_the_index<cursor<B>>(
            index, std::make_index_sequence<std::variant_size_v<T>>{},
            []<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
                return skip_schema<std::variant_alternative_t<I, T>>(std::move(item));
            },
            at);
    } else if constexpr (tuple_in_order<T>) {
        cursor<B> next = split_at(std::move(at), heads_of<T>.size()).rest();
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((next = skip_schema<type_of_member<I, T>>(std::move(next))), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return next;
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        const std::span<const B> item = at.remaining_bytes();
        front_and_rest<B> fixed = split_at(std::move(at), size);
        if (!fixed.rest()) [[unlikely]]
            return {};
        const std::span<const B, size> all = fixed.front().template first<size>();
        cursor<B> end = fixed.rest();
        const auto pass_the_last_dynamic_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            constexpr bool is_the_last =
                !has_a_fixed_size<type_of_member<I, T>> &&
                size_of_the_jump_table<T>(std::make_index_sequence<I + 1>{}) ==
                    size_of_the_jump_table<T>(std::make_index_sequence<count_of_members<T>>{});
            if constexpr (is_the_last)
                end = skip_schema<type_of_member<I, T>>(start_at(bytes_from(
                    item, argument_after_the_head_at<std::uint32_t, offset_of_the_member<T, I>()>(all))));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (pass_the_last_dynamic_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return end;
    } else if constexpr (container_of_elements_of_one_size<T>) {
        constexpr std::size_t size_of_the_heads = size_of_the_heads_before_the_elements<T>;
        constexpr std::size_t size_of_one = typed_vector<T> ? sizeof(std::byte) : size_of_an_element<T>();
        front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::uint32_t count = argument_after_the_head_at<std::uint32_t, tag_head_of<T>.size()>(
            heads.front().template first<size_of_the_heads>());
        return split_at(heads.rest(), saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_one}))
            .rest();
    } else {
        const std::span<const B> item = at.remaining_bytes();
        front_and_rest<B> heads = split_at(std::move(at), size_before_the_jump_table);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::uint32_t count = argument_after_the_head_at<std::uint32_t, head_of_an_array_of_two.size()>(
            heads.front().template first<size_before_the_jump_table>());
        if (count == 0)
            return split_at(heads.rest(), size_of_the_heads_before_the_elements<T>).rest();
        front_and_rest<B> last_entry = split_at(
            start_at(bytes_from(
                item, place_of_the_element<size_before_the_jump_table, size_of_an_offset>(count - 1))),
            size_of_an_offset);
        if (!last_entry.rest()) [[unlikely]]
            return {};
        cursor<B> at_the_last =
            start_at(bytes_from(item, argument_after_the_head_at<std::uint32_t, 0>(
                                          last_entry.front().template first<size_of_an_offset>())));
        if constexpr (map<T>)
            return skip_schema<typename T::mapped_type>(
                skip_schema<typename T::key_type>(std::move(at_the_last)));
        else
            return skip_schema<std::ranges::range_value_t<T>>(std::move(at_the_last));
    }
}

template <class Container, byte B, class Report>
constexpr bool each_element_has_the_layout_or_report(std::span<const B> elements, std::span<const B> encoded,
                                                     Report &report) noexcept
{
    constexpr std::size_t size = size_of_an_element<Container>();
    return std::ranges::all_of(chunk<size>(elements), [&](const auto &bytes) {
        const auto element = std::span<const B>{bytes}.template first<size>();
        if constexpr (map<Container>) {
            using key_type = typename Container::key_type;
            using mapped_type = typename Container::mapped_type;
            return the_fixed_part_has_the_layout_or_report<true, key_type>(
                       element.template first<encoded_size_of<key_type>()>(), encoded, report) &&
                   the_fixed_part_has_the_layout_or_report<true, mapped_type>(
                       element.template last<encoded_size_of<mapped_type>()>(), encoded, report);
        } else {
            return the_fixed_part_has_the_layout_or_report<true, std::ranges::range_value_t<Container>>(
                element, encoded, report);
        }
    });
}

template <class T, byte B, class Report>
constexpr cursor<B> check_schema(cursor<B> at, std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t remaining_at_the_start = at.remaining();
    const std::size_t place = place_in(encoded, at);
    std::uint32_t count = 0;
    if constexpr (has_a_fixed_size<T>) {
        constexpr std::size_t size = encoded_size_of<T>();
        front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
        if (!item.rest() || !the_fixed_part_has_the_layout_or_report<true, T>(
                                item.front().template first<size>(), encoded, report)) [[unlikely]]
            return {};
        return item.rest();
    } else if constexpr (string<T>) {
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<true, major_type_of<T>, size_of_an_element<T>()>(
                std::move(at), count, encoded, report);
#if defined(CBOR_CHECKS_UTF8)
        if constexpr (is_a_checked_text_string<T>) {
            if (content.rest() && !is_valid_utf8(content.front())) [[unlikely]] {
                report(errc::invalid_utf8, place);
                return {};
            }
        }
#endif
        return content.rest();
    } else if constexpr (is_a_tagged_item<T>) {
        cursor<B> content = pass_the_heads_or_report<true, tag_head_of<T>>(std::move(at), encoded, report);
        return content ? check_schema<content_of_t<T>>(std::move(content), encoded, report) : cursor<B>{};
    } else if constexpr (is_an_optional<T>) {
        if (at.starts_with(initial_byte_of_null))
            return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
        return check_schema<typename T::value_type>(std::move(at), encoded, report);
    } else if constexpr (is_a_variant<T>) {
        return read_the_selected_alternative<true>(
            std::type_identity<T>{}, std::move(at), encoded, report,
            [&]<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
                return check_schema<std::variant_alternative_t<I, T>>(std::move(item), encoded, report);
            });
    } else if constexpr (tuple_in_order<T>) {
        cursor<B> next = pass_the_heads_or_report<true, heads_of<T>>(std::move(at), encoded, report);
        const auto the_element_is_right = [&]<std::size_t I>(std::in_place_index_t<I>) {
            next = check_schema<type_of_member<I, T>>(std::move(next), encoded, report);
            return bool{next};
        };
        const bool every_element_is_right = next && [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (the_element_is_right(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return every_element_is_right ? next : cursor<B>{};
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        front_and_rest<B> fixed = split_at_or_report_the_end(std::move(at), size, encoded, report);
        if (!fixed.rest()) [[unlikely]]
            return {};
        const std::span<const B, size> all = fixed.front().template first<size>();
        if (!the_fixed_part_has_the_layout_or_report<true, T>(all, encoded, report)) [[unlikely]]
            return {};
        cursor<B> next = fixed.rest();
        const auto the_member_is_right = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>) {
                return true;
            } else {
                if (!the_entry_names_the_start_or_report<false>(
                        part<offset_of_the_member<T, I>(), size_of_an_offset>(all),
                        remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
                    return false;
                next = check_schema<type_of_member<I, T>>(std::move(next), encoded, report);
                return bool{next};
            }
        };
        const bool every_member_is_right = [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (the_member_is_right(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return every_member_is_right ? next : cursor<B>{};
    } else if constexpr (container_of_elements_of_one_size<T>) {
        constexpr std::size_t size_of_one = typed_vector<T> ? sizeof(std::byte) : size_of_an_element<T>();
        cursor<B> after_the_tag =
            pass_the_heads_or_report<true, tag_head_of<T>>(std::move(at), encoded, report);
        if (!after_the_tag) [[unlikely]]
            return {};
        const front_and_rest<B> content =
            split_at_the_counted_items_or_report<true, major_type_of_the_container<T>, size_of_one>(
                std::move(after_the_tag), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        if constexpr (typed_vector<T>) {
            if (!the_bytes_hold_whole_elements<std::ranges::range_value_t<T>>(count)) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        } else {
            if (!each_element_has_the_layout_or_report<T>(content.front(), encoded, report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const front_and_rest<B> table =
            read_the_jump_table_of<true, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        if constexpr (is_a_std_array<T>) {
            if (count != std::tuple_size_v<T>) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        return read_each_item_of_the_jump_table<true>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report, [&](cursor<B> next) {
                if constexpr (map<T>) {
                    cursor<B> value = check_schema<typename T::key_type>(std::move(next), encoded, report);
                    return value ? check_schema<typename T::mapped_type>(std::move(value), encoded, report)
                                 : cursor<B>{};
                } else {
                    return check_schema<std::ranges::range_value_t<T>>(std::move(next), encoded, report);
                }
            });
    }
}

} // namespace cbor::detail

#endif
