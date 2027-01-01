// The read and the write of a struct: a map of its members or an array of its elements (RFC 8949,
// section 3.1). https://www.rfc-editor.org/rfc/rfc8949#section-3.1
#ifndef CBOR_DETAIL_STRUCTURE_HPP
#define CBOR_DETAIL_STRUCTURE_HPP

#include "find_the_error.hpp"
#include "members.hpp"
#include "views.hpp"
#include "write.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <structure T>
consteval std::array<std::size_t, count_of_members<T>> members_in_the_order_of_their_keys()
{
    const auto names = names_of_members<T>();
    const auto name_of = [&](std::size_t place) { return std::span{names}.subspan(place).front(); };
    std::array<std::size_t, count_of_members<T>> order{};
    std::ranges::iota(order, std::size_t{0});
    std::ranges::sort(order, [&](std::size_t left, std::size_t right) {
        const std::string_view a = name_of(left);
        const std::string_view b = name_of(right);
        return a.size() != b.size() ? a.size() < b.size() : a < b;
    });
    return order;
}

template <structure T, std::size_t I>
inline constexpr std::size_t size_of_the_name = std::get<I>(names_of_members<T>()).size();

template <structure T, std::size_t I, byte B>
inline constexpr std::array<B, size_of_the_name<T, I>> name_in_bytes = [] {
    std::array<B, size_of_the_name<T, I>> bytes{};
    std::ranges::transform(std::get<I>(names_of_members<T>()), bytes.begin(), cast_to<B>);
    return bytes;
}();

template <structure T, std::size_t I, byte B>
constexpr bool is_the_name_of_the_member(std::span<const B> key) noexcept
{
    constexpr std::size_t size = size_of_the_name<T, I>;
    if (key.size() != size)
        return false;
    return std::ranges::equal(key.template first<size>(), name_in_bytes<T, I, B>);
}

template <structure T, byte B, std::size_t... I>
constexpr std::size_t index_of_the_member(std::span<const B> key, std::index_sequence<I...>) noexcept
{
    std::size_t index = sizeof...(I);
    if constexpr (sizeof...(I) != 0)
        std::ignore = ((is_the_name_of_the_member<T, I>(key) ? (index = I, true) : false) || ...);
    return index;
}

template <class M> struct item_of_the_member : std::type_identity<M> {};
template <class M> struct item_of_the_member<std::optional<M>> : std::type_identity<M> {};

template <source_of_items S, class M, class Report>
constexpr S read_or_report(S at, M &place, typename S::whole encoded, Report &report)
{
    const std::size_t offset = place_in(encoded, at);
    S next;
    if constexpr (is_an_optional<M> && !optional_item<M>)
        next = read(std::move(at), value_to_fill(place));
    else
        next = read(std::move(at), place);
    if constexpr (Report::is_wanted) {
        if (!next) {
            const auto report_the_error_inside = [&](auto &item) {
                const decode_result inside = find_the_error_inside_and_change(item, encoded, offset);
                report(inside.ec, inside.offset);
            };
            if constexpr (is_an_optional<M>)
                report_the_error_inside(place.has_value() ? *place : place.emplace());
            else
                report_the_error_inside(place);
        }
    }
    return next;
}

template <class T> consteval tag_of_the_type tag_of_the_alternative() noexcept;

template <structure T, source_of_items S, class Report>
constexpr S read_the_content_of_a_structure(S at, T &value, typename S::whole encoded, Report &report);

template <class S, structure T> constexpr void append_the_content_of_a_structure(S &sink, const T &value);

template <structure T, std::size_t I>
consteval std::optional<tag_of_the_type> checked_tag_of_the_entry() noexcept
{
    using item = typename item_of_the_member<type_of_member<I, T>>::type;
    static_assert(!is_an_optional<item>, "cbor: a member that is a std::optional of a std::optional has no "
                                         "form: a key is absent or present");
    constexpr std::optional<tag_of_the_type> entry = tag_of_the_entry<T, I>();
    if constexpr (entry.has_value() && entry->requirement == tag_requirement::not_a_tag)
        static_assert(
            tag_of_the_alternative<item>().requirement != tag_requirement::not_a_tag,
            "cbor: (member, cbor::untagged) takes away the tag of the member's type, and this type has none: "
            "only a struct, an enumeration or a cbor::tagged_item has a tag to take away");
    return entry;
}

template <byte B, class Report>
CBOR_COLD constexpr void report_the_error_of_the_tag(std::span<const B> encoded, std::size_t place_of_the_tag,
                                                     Report &report)
{
    if constexpr (Report::is_wanted) {
        const decode_result of_the_head = find_the_error_of_the_head(encoded.subspan(place_of_the_tag));
        if (of_the_head.ec != errc{})
            report(of_the_head.ec, place_of_the_tag + of_the_head.offset);
        else
            report(errc::incorrect_type, place_of_the_tag);
    }
}

template <byte B, class Report>
constexpr cursor<B> read_the_tag_or_report(cursor<B> at, tag_of_the_type tag, std::span<const B> encoded,
                                           Report &report)
{
    const std::size_t place_of_the_tag = place_in(encoded, at);
    cursor<B> next = read_the_tag(std::move(at), tag);
    if (!next) [[unlikely]]
        report_the_error_of_the_tag(encoded, place_of_the_tag, report);
    return next;
}

template <source_of_items S, class M, class Report>
constexpr S read_the_content_without_its_tag(S at, M &place, typename S::whole encoded, Report &report)
{
    if constexpr (structure<M>) {
        return read_the_content_of_a_structure(std::move(at), place, encoded, report);
    } else if constexpr (enumeration<M>) {
        std::underlying_type_t<M> number{};
        at = read_or_report(std::move(at), number, encoded, report);
        if (at)
            place = M{number};
        return at;
    } else {
        return read_or_report(std::move(at), place.content, encoded, report);
    }
}

template <tag_of_the_type Entry, source_of_items S, class M, class Report>
constexpr S read_the_item_with_the_tag_of_its_entry(S at, M &place, typename S::whole encoded, Report &report)
{
    if constexpr (Entry.requirement == tag_requirement::not_a_tag) {
        return read_the_content_without_its_tag(std::move(at), place, encoded, report);
    } else {
        at = read_the_tag_or_report(std::move(at), Entry, encoded, report);
        if (!at) [[unlikely]]
            return {};
        return read_or_report(std::move(at), place, encoded, report);
    }
}

template <std::size_t I, structure T, source_of_items S, class Report>
constexpr S read_the_member(S at, T &value, typename S::whole encoded, Report &report)
{
    constexpr std::optional<tag_of_the_type> entry = checked_tag_of_the_entry<T, I>();
    auto &place = member<I>(value);
    if constexpr (!entry.has_value()) {
        return read_or_report(std::move(at), place, encoded, report);
    } else if constexpr (is_an_optional<std::remove_cvref_t<decltype(place)>>) {
        if (is_at_null(at))
            return read_or_report(std::move(at), place, encoded, report);
        return read_the_item_with_the_tag_of_its_entry<*entry>(std::move(at), value_to_fill(place), encoded,
                                                               report);
    } else {
        return read_the_item_with_the_tag_of_its_entry<*entry>(std::move(at), place, encoded, report);
    }
}

template <tag_of_the_type Entry, class S, class M>
constexpr void append_the_item_with_the_tag_of_its_entry(S &sink, const M &item)
{
    if constexpr (Entry.requirement == tag_requirement::not_a_tag) {
        if constexpr (structure<M>)
            append_the_content_of_a_structure(sink, item);
        else if constexpr (enumeration<M>)
            append(sink, std::to_underlying(item));
        else
            append(sink, item.content);
    } else {
        append_the_tag(sink, Entry);
        append(sink, item);
    }
}

template <std::size_t I, structure T, class S, class M>
constexpr void append_the_item_of_the_member(S &sink, const M &item)
{
    constexpr std::optional<tag_of_the_type> entry = checked_tag_of_the_entry<T, I>();
    if constexpr (!entry.has_value()) {
        append(sink, item);
    } else if constexpr (is_an_optional<M>) {
        if (item)
            append_the_item_with_the_tag_of_its_entry<*entry>(sink, *item);
        else
            append(sink, nullptr);
    } else {
        append_the_item_with_the_tag_of_its_entry<*entry>(sink, item);
    }
}

template <structure T, std::size_t I> consteval std::size_t least_size_of_the_item_of_the_member() noexcept
{
    using M = type_of_member<I, T>;
    constexpr std::optional<tag_of_the_type> entry = checked_tag_of_the_entry<T, I>();
    if constexpr (!entry.has_value() || is_an_optional<M>)
        return least_size_on_the_wire<M>();
    else if constexpr (entry->requirement == tag_requirement::not_a_tag)
        return least_size_on_the_wire<M>() - least_size_of_the_tag(tag_of_the_alternative<M>());
    else
        return least_size_of_the_tag(*entry) + least_size_on_the_wire<M>();
}

template <structure T, std::size_t I>
inline constexpr auto key_on_the_wire = [] {
    constexpr shortest_head head = head_in_shortest_form(major_type::text_string, size_of_the_name<T, I>);
    std::array<std::byte, head.size + size_of_the_name<T, I>> bytes{};
    std::ranges::copy(head.used(), bytes.begin());
    std::ranges::copy(name_in_bytes<T, I, std::byte>, std::span{bytes}.subspan(head.size).begin());
    return bytes;
}();

template <structure T, std::size_t I> consteval std::size_t least_size_of_the_member() noexcept
{
    if constexpr (is_an_optional<type_of_member<I, T>>)
        return 0;
    else
        return key_on_the_wire<T, I>.size() + least_size_of_the_item_of_the_member<T, I>();
}

template <structure T, std::size_t... I>
consteval std::size_t least_size_of_the_members(std::index_sequence<I...>) noexcept
{
    return (std::size_t{} + ... + least_size_of_the_member<T, I>());
}

template <structure T, std::size_t... I>
consteval std::size_t count_of_the_members_that_must_come(std::index_sequence<I...>) noexcept
{
    return (std::size_t{} + ... + std::size_t{!is_an_optional<type_of_member<I, T>>});
}

template <structure T, std::size_t... I>
consteval std::size_t least_size_of_the_elements_of_a_structure(std::index_sequence<I...>) noexcept
{
    return (std::size_t{} + ... + least_size_of_the_item_of_the_member<T, I>());
}

template <class T>
    requires std::is_class_v<T>
consteval std::size_t least_size_of_a_structure() noexcept
{
    constexpr auto indices = std::make_index_sequence<count_of_members<T>>{};
    std::size_t size = 0;
    if constexpr (lists_its_elements<T>)
        size = head_in_shortest_form(major_type::array, count_of_members<T>).size +
               least_size_of_the_elements_of_a_structure<T>(indices);
    else
        size = head_in_shortest_form(major_type::map, count_of_the_members_that_must_come<T>(indices)).size +
               least_size_of_the_members<T>(indices);
    return size + least_size_of_the_tag(tag_of_the_struct<T>());
}

template <structure T, std::size_t... I>
constexpr bool every_member_that_must_come_was_seen(const std::array<bool, sizeof...(I)> &seen,
                                                    std::index_sequence<I...>) noexcept
{
    if constexpr (sizeof...(I) == 0)
        return true;
    else
        return ((std::get<I>(seen) || is_an_optional<type_of_member<I, T>>) && ...);
}

template <structure T, std::size_t... I>
constexpr void empty_each_optional_that_did_not_come(T &value, const std::array<bool, sizeof...(I)> &seen,
                                                     std::index_sequence<I...>) noexcept
{
    const auto empty = [](auto &one, bool was_seen) {
        if constexpr (is_an_optional<std::remove_cvref_t<decltype(one)>>) {
            if (!was_seen)
                one.reset();
        }
    };
    if constexpr (sizeof...(I) != 0)
        (empty(member<I>(value), std::get<I>(seen)), ...);
}

template <structure T> using members_that_were_seen = std::array<bool, count_of_members<T>>;

template <structure T, source_of_items S, class Report>
[[gnu::always_inline]] constexpr S
read_the_member_at_the_index(S at, std::size_t which, std::size_t place_of_the_key, T &value,
                             members_that_were_seen<T> &seen, typename S::whole encoded, Report &report)
{
    bool &was_seen = std::span{seen}.subspan(which).front();
    if (!the_key_is_new_or_report(!was_seen, place_of_the_key, report)) [[unlikely]]
        return {};
    was_seen = true;
    return call_at_the_index<S>(
        which, std::make_index_sequence<count_of_members<T>>{},
        []<std::size_t I>(std::in_place_index_t<I>, S from, T &to, typename S::whole all, Report &errors) {
            return read_the_member<I>(std::move(from), to, all, errors);
        },
        at, std::ref(value), encoded, std::ref(report));
}

template <structure T, class Report>
[[gnu::always_inline]] constexpr bool
complete_the_structure_or_report(T &value, const members_that_were_seen<T> &seen,
                                 std::size_t place_of_the_map, Report &report) noexcept
{
    constexpr auto indices = std::make_index_sequence<count_of_members<T>>{};
    if (!every_member_that_must_come_was_seen<T>(seen, indices)) [[unlikely]] {
        report(errc::key_not_found, place_of_the_map);
        return false;
    }
    empty_each_optional_that_did_not_come(value, seen, indices);
    return true;
}

template <structure T, byte B, class Report>
constexpr cursor<B> read_the_map_of_a_structure(cursor<B> at, T &value, std::span<const B> encoded,
                                                Report &report);

template <structure T, byte B, class Report>
constexpr cursor<B> read_the_array_of_a_structure(cursor<B> at, T &value, std::span<const B> encoded,
                                                  Report &report)
{
    const std::size_t place_of_the_array = place_in(encoded, at);
    head found{};
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (!takes<T>(found)) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_array);
        return {};
    }
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        std::ignore = ((at = read_the_member<I>(std::move(at), value, encoded, report), bool{at}) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    return at;
}

template <structure T, source_of_items S, class Report>
constexpr S read_the_content_of_a_structure(S at, T &value, typename S::whole encoded, Report &report)
{
    static_assert(!holds_itself<T>::value,
                  "cbor: a struct that holds itself is not read: its depth has no bound");
    if constexpr (lists_its_elements<T>)
        return read_the_array_of_a_structure(std::move(at), value, encoded, report);
    else
        return read_the_map_of_a_structure(std::move(at), value, encoded, report);
}

template <structure T, source_of_items S, class Report>
constexpr S read_structure(S at, T &value, typename S::whole encoded, Report &report)
{
    static_assert(std::default_initializable<T>,
                  "cbor: decode fills a T{}, so the class has a default constructor");
    if constexpr (struct_that_names_a_tag<T>) {
        at = read_the_tag_or_report(std::move(at), tag_of_the_struct<T>(), encoded, report);
        if (!at) [[unlikely]]
            return {};
    }
    return read_the_content_of_a_structure(std::move(at), value, encoded, report);
}

template <structure T, byte B, class Report>
constexpr cursor<B> read_the_map_of_a_structure(cursor<B> at, T &value, std::span<const B> encoded,
                                                Report &report)
{
    constexpr std::size_t count = count_of_members<T>;
    const std::size_t place_of_the_map = place_in(encoded, at);
    head found{};
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (found.major != major_type::map) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    members_that_were_seen<T> seen{};
    for (std::uint64_t pairs_read = 0; pairs_read < found.argument; ++pairs_read) {
        const std::size_t place_of_the_key = place_in(encoded, at);
        const cursor<B> at_the_key = at;
        head key{};
        at = read_head_or_report(std::move(at), key, encoded, report);
        if (!at) [[unlikely]]
            return {};
        std::size_t which = count;
        std::uint64_t items_to_skip = 1;
        if (key.major == major_type::text_string) {
            front_and_rest<B> content =
                split_at_or_report_the_end(std::move(at), key.argument, encoded, report);
            if (!content.rest()) [[unlikely]]
                return {};
            which = index_of_the_member<T>(content.front(), std::make_index_sequence<count>{});
            at = content.rest();
        } else {
            at = at_the_key;
            items_to_skip = 2;
        }
        if (which == count) {
            at = skip_data_items(std::move(at), items_to_skip, encoded, report);
            if (!at) [[unlikely]]
                return {};
            continue;
        }
        at = read_the_member_at_the_index(std::move(at), which, place_of_the_key, value, seen, encoded,
                                          report);
        if (!at) [[unlikely]]
            return {};
    }
    if (!complete_the_structure_or_report(value, seen, place_of_the_map, report)) [[unlikely]]
        return {};
    return at;
}

template <structure T> inline constexpr auto order_of_the_keys = members_in_the_order_of_their_keys<T>();

template <class S, structure T, std::size_t I>
constexpr void append_the_key_and_the_item_of_the_member(S &sink, const T &value)
{
    const auto &one = member<I>(value);
    if constexpr (is_an_optional<std::remove_cvref_t<decltype(one)>>) {
        if (one) {
            sink.put(key_on_the_wire<T, I>);
            append_the_item_of_the_member<I, T>(sink, *one);
        }
    } else {
        sink.put(key_on_the_wire<T, I>);
        append_the_item_of_the_member<I, T>(sink, one);
    }
}

template <class T> constexpr bool is_written(const T &one) noexcept
{
    if constexpr (is_an_optional<T>)
        return one.has_value();
    else
        return true;
}

template <structure T, std::size_t... I>
constexpr std::uint64_t count_of_the_members_that_are_written(const T &value,
                                                              std::index_sequence<I...>) noexcept
{
    return (std::uint64_t{0} + ... + (detail::is_written(member<I>(value)) ? 1U : 0U));
}

template <class S, structure T> constexpr void append(S &sink, const T &value)
{
    append_the_tag(sink, tag_of_the_struct<T>());
    append_the_content_of_a_structure(sink, value);
}

template <class S, structure T> constexpr void append_the_content_of_a_structure(S &sink, const T &value)
{
    constexpr std::size_t count = count_of_members<T>;
    constexpr auto indices = std::make_index_sequence<count>{};
    if constexpr (lists_its_elements<T>) {
        sink.put(head_in_shortest_form(major_type::array, count).used());
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (append_the_item_of_the_member<I, T>(sink, member<I>(value)), ...);
        }(indices);
    } else {
        sink.put(head_in_shortest_form(major_type::map, count_of_the_members_that_are_written(value, indices))
                     .used());
        [&]<std::size_t... K>(std::index_sequence<K...>) {
            (append_the_key_and_the_item_of_the_member<S, T, std::get<K>(order_of_the_keys<T>)>(sink, value),
             ...);
        }(indices);
    }
}

} // namespace cbor::detail

#endif
