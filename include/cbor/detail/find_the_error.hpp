// The search for the kind and the place of an error, after a read failed.
#ifndef CBOR_DETAIL_FIND_THE_ERROR_HPP
#define CBOR_DETAIL_FIND_THE_ERROR_HPP

#include "bignum.hpp"
#include "floating_point.hpp"
#include "time_tags.hpp"
#include "typed_array.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

template <tagged_standard_type T, byte B>
constexpr decode_result find_the_error_behind_the_tag(std::span<const B> encoded);

template <tagged_standard_type T, byte B>
constexpr decode_result find_the_error_of_a_standard_type(std::span<const B> encoded);

template <stands_for_a_data_item T, byte B>
constexpr decode_result find_the_error_and_change(T &value, std::span<const B> encoded);

template <stands_for_a_data_item T, byte B>
constexpr decode_result find_the_error_inside_and_change(T &value, std::span<const B> encoded,
                                                         std::size_t place)
{
    decode_result inside = find_the_error_and_change(value, encoded.subspan(place));
    inside.offset += place;
    return inside;
}

template <class T, byte B>
CBOR_COLD constexpr decode_result
find_the_error_behind_the_tag_of_the_type_and_change(T &value, std::span<const B> encoded,
                                                     tag_of_the_type tag)
{
    const std::size_t place_of_the_tag = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    const cursor<B> content = read_the_tag(start_at(encoded), tag);
    if (!content)
        return {place_of_the_tag, errc::incorrect_type};
    return find_the_error_inside_and_change(value, encoded, place_in(encoded, content));
}

template <byte B>
CBOR_COLD constexpr decode_result find_the_error_of_the_byte_string(std::span<const B> encoded,
                                                                    std::size_t place_of_the_bytes,
                                                                    head &of_the_bytes) noexcept
{
    const decode_result of_the_head = find_the_error_of_the_head(encoded.subspan(place_of_the_bytes));
    if (of_the_head.ec != errc{})
        return {place_of_the_bytes + of_the_head.offset, of_the_head.ec};
    const cursor<B> after_the_head = read_head(start_at(encoded.subspan(place_of_the_bytes)), of_the_bytes);
    if (of_the_bytes.major != major_type::byte_string)
        return {place_of_the_bytes, errc::incorrect_type};
    if (!split_at(after_the_head, of_the_bytes.argument).rest())
        return {encoded.size(), errc::unexpected_end};
    return {place_of_the_bytes, errc{}};
}

template <stands_for_a_data_item T, byte B>
CBOR_COLD constexpr decode_result find_the_error_of_an_item_with_no_tag_and_change(T &value,
                                                                                   std::span<const B> encoded)
{
    std::ignore = value;
    const std::size_t place_of_the_head = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    head found{};
    cursor<B> next = read_head(start_at(encoded), found);
    if (!takes<T>(found))
        return {place_of_the_head, errc::incorrect_type};
    if constexpr (integer_of_128_bits<T> || is_the_bignum<T> || big_integer_of_a_library<T>) {
        const errc when_the_item_is_read =
            is_the_bignum<T> ? errc::not_well_formed : errc::result_out_of_range;
        if (found.major != major_type::tag)
            return {place_of_the_head, when_the_item_is_read};
        head of_the_bytes{};
        const decode_result of_the_byte_string =
            find_the_error_of_the_byte_string(encoded, place_in(encoded, next), of_the_bytes);
        if (of_the_byte_string.ec != errc{})
            return of_the_byte_string;
        return {place_of_the_head, when_the_item_is_read};
    } else if constexpr (typed_array_that_is_read<T>) {
        using E = std::ranges::range_value_t<T>;
        if (found.major == major_type::array) {
            if constexpr (is_a_std_array<T>) {
                if (found.argument != std::tuple_size_v<T>)
                    return {place_of_the_head, errc::incorrect_type};
            }
            for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
                E probe{};
                const std::size_t place = place_in(encoded, next);
                next = read(std::move(next), probe);
                if (!next)
                    return find_the_error_inside_and_change(probe, encoded, place);
            }
            return {place_of_the_head, errc::not_well_formed};
        }
        if (order_that_the_tag_states<E>(found.argument) == order_of_a_typed_array::none)
            return {place_of_the_head, errc::incorrect_type};
        head of_the_bytes{};
        const decode_result of_the_byte_string =
            find_the_error_of_the_byte_string(encoded, place_in(encoded, next), of_the_bytes);
        if (of_the_byte_string.ec != errc{})
            return of_the_byte_string;
        if (!the_bytes_hold_whole_elements<E>(of_the_bytes.argument))
            return {place_of_the_head, errc::incorrect_type};
        if constexpr (is_a_std_array<T>) {
            if (of_the_bytes.argument / sizeof(E) != std::tuple_size_v<T>)
                return {place_of_the_head, errc::incorrect_type};
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (set<T>) {
        std::size_t place_of_the_array = place_of_the_head;
        if (found.major == major_type::tag) {
            place_of_the_array = place_in(encoded, next);
            const decode_result of_the_head_of_the_array =
                find_the_error_of_the_head(encoded.subspan(place_of_the_array));
            if (of_the_head_of_the_array.ec != errc{})
                return {place_of_the_array + of_the_head_of_the_array.offset, of_the_head_of_the_array.ec};
            next = read_head(std::move(next), found);
            if (found.major != major_type::array)
                return {place_of_the_array, errc::incorrect_type};
        }
        value.clear();
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            auto key = value_with_the_allocator_of<typename T::key_type>(value);
            const std::size_t place = place_in(encoded, next);
            next = read(std::move(next), key);
            if (!next)
                return find_the_error_inside_and_change(key, encoded, place);
            if (!value.insert(std::move(key)).second)
                return {place, errc::duplicate_key};
        }
        return {place_of_the_array, errc::not_well_formed};
    } else if constexpr (array_of_items<T>) {
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            auto probe = value_with_the_allocator_of<std::ranges::range_value_t<T>>(value);
            const std::size_t place = place_in(encoded, next);
            next = read(std::move(next), probe);
            if (!next)
                return find_the_error_inside_and_change(probe, encoded, place);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (tuple_of_items<T>) {
        decode_result of_the_first_element_that_fails{place_of_the_head, errc::not_well_formed};
        const auto the_element_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
            std::tuple_element_t<I, T> &element = std::get<I>(value);
            const std::size_t place = place_in(encoded, next);
            next = read(std::move(next), element);
            if (!next)
                of_the_first_element_that_fails = find_the_error_inside_and_change(element, encoded, place);
            return bool{next};
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            std::ignore = (the_element_is_read(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
        return of_the_first_element_that_fails;
    } else if constexpr (map<T>) {
        value.clear();
        for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
            auto key = value_with_the_allocator_of<typename T::key_type>(value);
            const std::size_t place_of_the_key = place_in(encoded, next);
            next = read(std::move(next), key);
            if (!next)
                return find_the_error_inside_and_change(key, encoded, place_of_the_key);
            const auto [place, inserted] = value.try_emplace(std::move(key));
            if (!inserted)
                return {place_of_the_key, errc::duplicate_key};
            const std::size_t place_of_the_value = place_in(encoded, next);
            give_the_allocator_to_the_element(value, place->second);
            next = read(std::move(next), place->second);
            if (!next)
                return find_the_error_inside_and_change(place->second, encoded, place_of_the_value);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (character<T>) {
        const front_and_rest<B> content = split_at(std::move(next), found.argument);
        if (!content.rest())
            return {encoded.size(), errc::unexpected_end};
        if (content.front().size() > rfc3629::most_octets_of_a_character)
            return {place_of_the_head, errc::result_out_of_range};
        for (std::span<const B> left = content.front(); !left.empty();) {
            const character_and_its_octets first = first_character_of(left);
            if (first.count_of_octets == 0)
                return {place_of_the_head, errc::invalid_utf8};
            left = left.subspan(first.count_of_octets);
        }
        return {place_of_the_head, errc::result_out_of_range};
    } else if constexpr (string<T>) {
        if (!split_at(std::move(next), found.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        return {place_of_the_head, errc::invalid_utf8};
    } else if constexpr (byte_string_of_fixed_size<T>) {
        if (!split_at(std::move(next), found.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        return {place_of_the_head, errc::not_well_formed};
    } else {
        return {place_of_the_head, errc::result_out_of_range};
    }
}

template <stands_for_a_data_item T, byte B>
CBOR_COLD constexpr decode_result find_the_error_and_change(T &value, std::span<const B> encoded)
{
    if constexpr (optional_item<T>) {
        return find_the_error_and_change(value.has_value() ? *value : value.emplace(), encoded);
    } else if constexpr (structure<T>) {
        report_of_the_error report;
        std::ignore = read_structure(start_at(encoded), value, encoded, report);
        return report.found;
    } else if constexpr (is_the_data_item<T>) {
        report_of_the_error report;
        std::ignore = skip_data_items(start_at(encoded), 1, encoded, report);
        return report.found;
    } else if constexpr (is_a_tagged_item<T>) {
        return [&]<class C, tag_of_the_type Tag>(basic_tagged_item<C, Tag> &item) {
            return find_the_error_behind_the_tag_of_the_type_and_change(item.content, encoded, Tag);
        }(value);
    } else if constexpr (enumeration<T>) {
        std::underlying_type_t<T> number{};
        if constexpr (enumeration_that_names_a_tag<T>)
            return find_the_error_behind_the_tag_of_the_type_and_change(number, encoded,
                                                                        tag_of_the_enumeration<T>());
        else
            return find_the_error_of_an_item_with_no_tag_and_change(number, encoded);
    } else if constexpr (tagged_standard_type<T>) {
        return find_the_error_of_a_standard_type<T>(encoded);
    } else if constexpr (extended_time_or_duration<T>) {
        report_of_the_error report;
        std::ignore = read_the_extended_type(start_at(encoded), value, encoded, report);
        return report.found;
    } else if constexpr (type_with_tags_of_its_own<T>) {
        report_of_the_error report;
        std::ignore = read_or_report(start_at(encoded), value, encoded, report);
        return report.found;
    } else if constexpr (is_a_variant<T>) {
        report_of_the_error report;
        std::ignore = read_the_alternative_that_the_head_selects(start_at(encoded), value, encoded, report);
        return report.found;
    } else {
        return find_the_error_of_an_item_with_no_tag_and_change(value, encoded);
    }
}

} // namespace cbor::detail

#endif
