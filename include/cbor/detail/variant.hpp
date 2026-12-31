// The read and the write of a std::variant, whose alternative the head of the item selects.
#ifndef CBOR_DETAIL_VARIANT_HPP
#define CBOR_DETAIL_VARIANT_HPP

#include "access.hpp"
#include "structure.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

template <class T> consteval tag_of_the_type tag_of_the_alternative() noexcept
{
    if constexpr (structure<T>)
        return tag_of_the_struct<T>();
    else if constexpr (enumeration<T>)
        return tag_of_the_enumeration<T>();
    else if constexpr (is_a_tagged_item<T>)
        return []<class C, tag_of_the_type Tag>(std::type_identity<basic_tagged_item<C, Tag>>) {
            return Tag;
        }(std::type_identity<T>{});
    else
        return {0, tag_requirement::not_a_tag};
}

template <class T>
inline constexpr bool has_an_optional_tag =
    tag_of_the_alternative<T>().requirement == tag_requirement::optional_tag;

template <class T>
inline constexpr bool is_selected_by_its_tag =
    tag_of_the_alternative<T>().requirement == tag_requirement::tag || tagged_standard_type<T> ||
    extended_time_or_duration<T>;

template <class T> struct tag_number_of_the_alternative {
    static constexpr std::uint64_t value = tag_of_the_alternative<T>().number;
};
template <tagged_standard_type T> struct tag_number_of_the_alternative<T> {
    static constexpr std::uint64_t value = tag_of_the_standard_type<T>;
};
template <extended_time_or_duration T> struct tag_number_of_the_alternative<T> {
    static constexpr std::uint64_t value = tag_of_the_extended_type<T>;
};
template <class... Ts>
inline constexpr bool is_a_variant_of_data_items<std::variant<Ts...>> = (stands_for_a_data_item<Ts> && ...);

template <class T> inline constexpr bool holds_no_negative_number = unsigned_integer<T>;
template <class T>
inline constexpr bool holds_a_negative_number =
    signed_integer<T> || is_the_bignum<T> || big_integer_of_a_library<T>;
#if defined(__SIZEOF_INT128__)
template <> inline constexpr bool holds_no_negative_number<unsigned_integer_of_128_bits> = true;
template <> inline constexpr bool holds_a_negative_number<signed_integer_of_128_bits> = true;
#endif
template <enumeration T>
inline constexpr bool holds_no_negative_number<T> = holds_no_negative_number<std::underlying_type_t<T>>;
template <enumeration T>
inline constexpr bool holds_a_negative_number<T> = holds_a_negative_number<std::underlying_type_t<T>>;
template <class T>
inline constexpr bool holds_no_negative_number<std::optional<T>> = holds_no_negative_number<T>;
template <class T>
inline constexpr bool holds_a_negative_number<std::optional<T>> = holds_a_negative_number<T>;

template <class T, bool range_is_checked> constexpr bool the_alternative_takes(const head &found) noexcept;

template <class T, bool range_is_checked>
constexpr bool the_content_of_the_alternative_takes(const head &found) noexcept
{
    if constexpr (structure<T>)
        return takes<T>(found);
    else if constexpr (enumeration<T>)
        return the_alternative_takes<std::underlying_type_t<T>, range_is_checked>(found);
    else
        return the_alternative_takes<decltype(T::content), range_is_checked>(found);
}

template <class T, bool range_is_checked> constexpr bool the_alternative_takes(const head &found) noexcept
{
    if constexpr (is_selected_by_its_tag<T>)
        return found.major == major_type::tag && found.argument == tag_number_of_the_alternative<T>::value;
    else if constexpr (has_an_optional_tag<T>)
        return (found.major == major_type::tag &&
                found.argument == tag_number_of_the_alternative<T>::value) ||
               the_content_of_the_alternative_takes<T, range_is_checked>(found);
    else if constexpr (enumeration<T>)
        return the_alternative_takes<std::underlying_type_t<T>, range_is_checked>(found);
    else if constexpr (unsigned_integer<T> || signed_integer<T>)
        return takes<T>(found) && (!range_is_checked || std::in_range<T>(found.argument));
    else if constexpr (floating_point<T>)
        return is_a_floating_point_number(found);
    else if constexpr (is_an_optional<T>)
        return takes<std::nullptr_t>(found) ||
               the_alternative_takes<typename T::value_type, range_is_checked>(found);
    else if constexpr (is_a_variant<T>)
        return [&]<class... Us>(std::type_identity<std::variant<Us...>>) {
            return (the_alternative_takes<Us, range_is_checked>(found) || ...);
        }(std::type_identity<T>{});
    else
        return takes<T>(found);
}

template <class... Ts> constexpr std::size_t index_of_the_alternative_that_takes(const head &found) noexcept
{
    const std::array<bool, sizeof...(Ts)> takes_it{the_alternative_takes<Ts, true>(found)...};
    if (found.major == major_type::unsigned_integer) {
        const std::array<bool, sizeof...(Ts)> takes_it_and_holds_no_negative{
            (holds_no_negative_number<Ts> && the_alternative_takes<Ts, true>(found))...};
        const auto first = std::ranges::find(takes_it_and_holds_no_negative, true);
        if (first != takes_it_and_holds_no_negative.end())
            return static_cast<std::size_t>(first - takes_it_and_holds_no_negative.begin());
    }
    const auto selected = static_cast<std::size_t>(std::ranges::find(takes_it, true) - takes_it.begin());
    const bool an_alternative_is_found = selected != sizeof...(Ts);
    if (an_alternative_is_found || !is_an_integer(found) || (the_alternative_takes<Ts, false>(found) || ...))
        return selected;
    const head number_of_double_precision{.major = major_type::simple_or_float,
                                          .information = rfc8949::information_of_double_precision,
                                          .argument = 0};
    const std::array<bool, sizeof...(Ts)> takes_a_float{
        the_alternative_takes<Ts, true>(number_of_double_precision)...};
    return static_cast<std::size_t>(std::ranges::find(takes_a_float, true) - takes_a_float.begin());
}

template <class T>
constexpr void add_the_numbers_that_the_alternative_names(std::vector<std::uint64_t> &numbers)
{
    if constexpr (is_selected_by_its_tag<T>) {
        numbers.push_back(tag_number_of_the_alternative<T>::value);
    } else if constexpr (type_with_tags_of_its_own<T>) {
        numbers.append_range(tags_of_its_own<T>);
    } else if constexpr (has_an_optional_tag<T>) {
        numbers.push_back(tag_number_of_the_alternative<T>::value);
        if constexpr (is_a_tagged_item<T>)
            add_the_numbers_that_the_alternative_names<decltype(T::content)>(numbers);
        else if constexpr (lists_its_elements<T>)
            numbers.push_back(count_of_members<T>);
    } else if constexpr (lists_its_elements<T>)
        numbers.push_back(count_of_members<T>);
    else if constexpr (requires { std::tuple_size<T>::value; })
        numbers.push_back(std::tuple_size_v<T>);
    else if constexpr (is_an_optional<T>)
        add_the_numbers_that_the_alternative_names<typename T::value_type>(numbers);
    else if constexpr (is_a_variant<T>)
        [&]<class... Us>(std::type_identity<std::variant<Us...>>) {
            (add_the_numbers_that_the_alternative_names<Us>(numbers), ...);
        }(std::type_identity<T>{});
}

inline constexpr std::uint64_t greatest_argument_of_one_byte = 255;

template <class... Ts> constexpr bool no_two_alternatives_take_one_head()
{
    std::vector<std::uint64_t> arguments{0, greatest_argument_of_one_byte, tag_of_a_set};
    (add_the_numbers_that_the_alternative_names<Ts>(arguments), ...);
    const auto two_alternatives_take = [&](const head &found) {
        std::size_t takers = 0;
        std::size_t with_no_negative = 0;
        std::size_t with_a_negative = 0;
        const auto count_the_alternative = [&]<class T>(std::type_identity<T>) {
            if (!the_alternative_takes<T, true>(found))
                return;
            ++takers;
            with_no_negative += std::size_t{holds_no_negative_number<T>};
            with_a_negative += std::size_t{holds_a_negative_number<T>};
        };
        (count_the_alternative(std::type_identity<Ts>{}), ...);
        const bool the_rule_of_major_type_0_selects = found.major == major_type::unsigned_integer &&
                                                      takers == 2 && with_no_negative == 1 &&
                                                      with_a_negative == 1;
        return takers > 1 && !the_rule_of_major_type_0_selects;
    };
    for (unsigned initial = 0; initial <= greatest_argument_of_one_byte; ++initial) {
        head found{};
        read_the_initial_byte(static_cast<std::uint8_t>(initial), found);
        if (found.information > rfc8949::greatest_information_with_following_bytes)
            continue;
        if (found.information < rfc8949::least_information_with_following_bytes) {
            if (two_alternatives_take(found))
                return false;
            continue;
        }
        for (const std::uint64_t argument : arguments) {
            found.argument = argument;
            if (two_alternatives_take(found))
                return false;
        }
    }
    return true;
}

template <class... Ts>
inline constexpr bool the_head_selects_the_alternative = [] {
    static_assert(no_two_alternatives_take_one_head<Ts...>(),
                  "cbor: the head of an item selects the alternative of a std::variant, so no two "
                  "alternatives take one head");
    return true;
}();

template <byte B, class... Ts, class Report>
constexpr cursor<B> read_the_alternative_that_the_head_selects(cursor<B> at, std::variant<Ts...> &value,
                                                               std::span<const B> encoded, Report &report)
{
    static_assert(the_head_selects_the_alternative<Ts...>);
    const std::size_t place_of_the_head = place_in(encoded, at);
    head found{};
    if (!at.reads_the_next_head(found)) [[unlikely]]
        return read_head_or_report(std::move(at), found, encoded, report);
    constexpr std::size_t no_alternative = sizeof...(Ts);
    const std::size_t selected = index_of_the_alternative_that_takes<Ts...>(found);
    if (selected == no_alternative) [[unlikely]] {
        const bool an_alternative_takes_the_major_type = (the_alternative_takes<Ts, false>(found) || ...);
        report(an_alternative_takes_the_major_type ? errc::result_out_of_range : errc::incorrect_type,
               place_of_the_head);
        return {};
    }
    call_at_the_index(
        selected, std::index_sequence_for<Ts...>{}, [&]<std::size_t I>(std::in_place_index_t<I>) {
            using Alternative = std::variant_alternative_t<I, std::variant<Ts...>>;
            Alternative &alternative = alternative_to_fill<I>(value);
            if constexpr (!is_selected_by_its_tag<Alternative> || enumeration_that_names_a_tag<Alternative>) {
                at = read(std::move(at), alternative);
                if constexpr (Report::is_wanted) {
                    if (!at) {
                        const decode_result inside =
                            find_the_error_inside_and_change(alternative, encoded, place_of_the_head);
                        report(inside.ec, inside.offset);
                    }
                }
            } else if constexpr (extended_time_or_duration<Alternative>) {
                head tag{};
                at = read_behind_the_tag_of_rfc9581(read_head(std::move(at), tag), alternative, encoded,
                                                    report);
            } else if constexpr (tagged_standard_type<Alternative>) {
                head tag{};
                at = read_head(std::move(at), tag);
                const std::size_t place_of_the_content = place_in(encoded, at);
                at = read_behind_the_tag(std::move(at), alternative);
                if constexpr (Report::is_wanted) {
                    if (!at) {
                        const decode_result inside =
                            find_the_error_behind_the_tag<Alternative>(encoded.subspan(place_of_the_content));
                        report(inside.ec, place_of_the_content + inside.offset);
                    }
                }
            } else {
                head tag{};
                at = read_the_content_without_its_tag(read_head(std::move(at), tag), alternative, encoded,
                                                      report);
            }
        });
    return at;
}

template <byte B, class... Ts>
    requires stands_for_a_data_item<std::variant<Ts...>>
constexpr cursor<B> read(cursor<B> at, std::variant<Ts...> &value)
{
    no_report report;
    return read_the_alternative_that_the_head_selects(std::move(at), value, std::span<const B>{}, report);
}

template <class S, class... Ts>
    requires stands_for_a_data_item<std::variant<Ts...>>
constexpr void append(S &sink, const std::variant<Ts...> &value)
{
    static_assert(the_head_selects_the_alternative<Ts...>);
    if (value.valueless_by_exception()) [[unlikely]] {
        sink.has_a_variant_with_no_value = true;
        return;
    }
    call_at_the_index(
        value.index(), std::index_sequence_for<Ts...>{},
        [&]<std::size_t I>(std::in_place_index_t<I>) { append(sink, *std::get_if<I>(&value)); });
}

} // namespace cbor::detail

#endif
