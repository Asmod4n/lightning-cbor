// cbor::structs: a CBOR data item becomes a C++ value, and a C++ value becomes a CBOR data item (RFC 8949).
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_STRUCTS_HPP
#define CBOR_STRUCTS_HPP

#include "core.hpp"
#include "members.hpp"

#include <functional>
#include <numeric>
#include <tuple>
#include <vector>

namespace cbor
{

namespace detail
{

template <class T, class... Seen> struct holds_itself : std::false_type {};
template <class T, class... Seen>
    requires(std::same_as<T, Seen> || ...)
struct holds_itself<T, Seen...> : std::true_type {};
template <class T, class... Seen>
    requires(array_of_items<T> || set<T>) && (!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : holds_itself<std::ranges::range_value_t<T>, Seen...> {};
template <map T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : std::bool_constant<holds_itself<typename T::key_type, Seen...>::value ||
                                                     holds_itself<typename T::mapped_type, Seen...>::value> {
};
template <class T, class... Seen>
struct holds_itself<std::optional<T>, Seen...> : holds_itself<T, Seen...> {};
template <class T, tag_of_the_type Tag, class... Seen>
struct holds_itself<basic_tagged_item<T, Tag>, Seen...> : holds_itself<T, Seen...> {};
template <class... Ts, class... Seen>
struct holds_itself<std::variant<Ts...>, Seen...>
    : std::bool_constant<(holds_itself<Ts, Seen...>::value || ...)> {};
template <class First, class Second, class... Seen>
struct holds_itself<std::pair<First, Second>, Seen...>
    : std::bool_constant<holds_itself<First, Seen...>::value || holds_itself<Second, Seen...>::value> {};
template <class... Ts, class... Seen>
struct holds_itself<std::tuple<Ts...>, Seen...>
    : std::bool_constant<(holds_itself<Ts, Seen...>::value || ...)> {};
template <class T, class Indices, class... Seen> struct a_member_holds;
template <class T, std::size_t... I, class... Seen>
struct a_member_holds<T, std::index_sequence<I...>, Seen...>
    : std::bool_constant<(holds_itself<type_of_member<I, T>, T, Seen...>::value || ...)> {};
template <structure T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : a_member_holds<T, std::make_index_sequence<count_of_members<T>>, Seen...> {
};

template <class T> struct views_in<std::optional<T>> : views_in<T> {};
template <class T, class Indices> struct views_in_a_member;
template <class T, std::size_t... I>
struct views_in_a_member<T, std::index_sequence<I...>>
    : std::bool_constant<(views_in<type_of_member<I, T>>::value || ...)> {};
template <structure T>
struct views_in<T> : std::conditional_t<holds_itself<T>::value, std::false_type,
                                        views_in_a_member<T, std::make_index_sequence<count_of_members<T>>>> {
};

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

template <byte B, class M, class Report>
constexpr cursor<B> read_or_report(cursor<B> at, M &place, std::span<const B> encoded, Report &report)
{
    const std::size_t offset = place_in(encoded, at);
    cursor<B> next;
    if constexpr (is_an_optional<M> && !optional_item<M>)
        next = read(std::move(at), place.emplace());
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

template <structure T, byte B, class Report>
constexpr cursor<B> read_the_content_of_a_structure(cursor<B> at, T &value, std::span<const B> encoded,
                                                    Report &report);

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

template <byte B, class M, class Report>
constexpr cursor<B> read_the_content_without_its_tag(cursor<B> at, M &place, std::span<const B> encoded,
                                                     Report &report)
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

template <tag_of_the_type Entry, byte B, class M, class Report>
constexpr cursor<B> read_the_item_with_the_tag_of_its_entry(cursor<B> at, M &place,
                                                            std::span<const B> encoded, Report &report)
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

template <std::size_t I, structure T, byte B, class Report>
constexpr cursor<B> read_the_member(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::optional<tag_of_the_type> entry = checked_tag_of_the_entry<T, I>();
    auto &place = member<I>(value);
    if constexpr (!entry.has_value()) {
        return read_or_report(std::move(at), place, encoded, report);
    } else if constexpr (is_an_optional<std::remove_cvref_t<decltype(place)>>) {
        if (at.starts_with(initial_byte_of_null))
            return read_or_report(std::move(at), place, encoded, report);
        return read_the_item_with_the_tag_of_its_entry<*entry>(std::move(at), place.emplace(), encoded,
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

template <structure T, byte B, class Report>
constexpr cursor<B> read_the_content_of_a_structure(cursor<B> at, T &value, std::span<const B> encoded,
                                                    Report &report)
{
    static_assert(!holds_itself<T>::value,
                  "cbor: a struct that holds itself is not read: its depth has no bound");
    if constexpr (lists_its_elements<T>)
        return read_the_array_of_a_structure(std::move(at), value, encoded, report);
    else
        return read_the_map_of_a_structure(std::move(at), value, encoded, report);
}

template <structure T, byte B, class Report>
constexpr cursor<B> read_structure(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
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
    constexpr auto indices = std::make_index_sequence<count>{};
    const std::size_t place_of_the_map = place_in(encoded, at);
    head found{};
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (found.major != major_type::map) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    std::array<bool, count> seen{};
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
            which = index_of_the_member<T>(content.front(), indices);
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
        bool &was_seen = std::span{seen}.subspan(which).front();
        if (!the_key_is_new_or_report(!was_seen, place_of_the_key, report)) [[unlikely]]
            return {};
        was_seen = true;
        at = call_at_the_index<cursor<B>>(
            which, indices,
            []<std::size_t I>(std::in_place_index_t<I>, cursor<B> from, T &to, std::span<const B> all,
                              Report &errors) {
                return read_the_member<I>(std::move(from), to, all, errors);
            },
            at, std::ref(value), encoded, std::ref(report));
        if (!at) [[unlikely]]
            return {};
    }
    if (!every_member_that_must_come_was_seen<T>(seen, indices)) [[unlikely]] {
        report(errc::key_not_found, place_of_the_map);
        return {};
    }
    empty_each_optional_that_did_not_come(value, seen, indices);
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
inline constexpr bool is_a_variant_of_data_items<std::variant<Ts...>> = (data_item<Ts> && ...);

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
    constexpr std::array<bool, sizeof...(Ts)> holds_no_negative{holds_no_negative_number<Ts>...};
    if (found.major == major_type::unsigned_integer) {
        for (std::size_t i = 0; i < sizeof...(Ts); ++i) {
            if (takes_it[i] && holds_no_negative[i])
                return i;
        }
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
    constexpr std::array<bool, sizeof...(Ts)> holds_no_negative{holds_no_negative_number<Ts>...};
    constexpr std::array<bool, sizeof...(Ts)> holds_a_negative{holds_a_negative_number<Ts>...};
    const auto two_alternatives_take = [&](const head &found) {
        const std::array<bool, sizeof...(Ts)> takes_it{the_alternative_takes<Ts, true>(found)...};
        std::size_t takers = 0;
        std::size_t with_no_negative = 0;
        std::size_t with_a_negative = 0;
        for (std::size_t i = 0; i < sizeof...(Ts); ++i) {
            if (!takes_it[i])
                continue;
            ++takers;
            with_no_negative += std::size_t{holds_no_negative[i]};
            with_a_negative += std::size_t{holds_a_negative[i]};
        }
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
    requires data_item<std::variant<Ts...>>
constexpr cursor<B> read(cursor<B> at, std::variant<Ts...> &value)
{
    no_report report;
    return read_the_alternative_that_the_head_selects(std::move(at), value, std::span<const B>{}, report);
}

template <class S, class... Ts>
    requires data_item<std::variant<Ts...>>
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

} // namespace detail

template <class T, class Bytes = std::vector<std::byte>> class owning;

namespace detail
{
template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded,
                                           owning<T, std::vector<B, A>> &destination);
}

/// A value together with the bytes that its views point into. The bytes live as long as the value.
/// `*` and `->` reach the value of a named object only.
template <class T, class Bytes> class owning
{
    Bytes bytes;
    T value{};
    template <byte B, class A, detail::data_item U>
    friend constexpr decode_result detail::decode_into_owning(std::vector<B, A> &&encoded,
                                                              owning<U, std::vector<B, A>> &destination);

  public:
    constexpr owning() = default;
    owning(const owning &) = delete;
    owning &operator=(const owning &) = delete;
    constexpr ~owning() = default;
    constexpr owning(owning &&from) noexcept
        : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})}
    {
    }
    constexpr owning &operator=(owning &&from) noexcept
        requires std::allocator_traits<
                     typename Bytes::allocator_type>::propagate_on_container_move_assignment::value
                 || std::allocator_traits<typename Bytes::allocator_type>::is_always_equal::value
    {
        value = T{};
        bytes = std::move(from.bytes);
        value = std::exchange(from.value, T{});
        return *this;
    }
    constexpr const T &operator*() const & noexcept { return value; }
    void operator*() const && = delete;
    constexpr const T *operator->() const & noexcept { return &value; }
    void operator->() const && = delete;
};

namespace detail
{
template <byte B, data_item T>
CBOR_COLD constexpr decode_result decode_behind_the_tags_of_self_described_cbor(std::span<const B> bytes,
                                                                                T &value)
{
    std::size_t passed = 0;
    while (const cursor<B> behind =
               read_the_tag_number(start_at(bytes.subspan(passed)), tag_of_self_described_cbor))
        passed = place_in(bytes, behind);
    const std::span<const B> item = bytes.subspan(passed);
    empty_and_keep_the_allocator(value);
    if (passed != 0) {
        const cursor<B> end = read(start_at(item), value);
        if (end)
            return {place_in(bytes, end), errc{}};
        empty_and_keep_the_allocator(value);
    }
    const decode_result of_the_item = find_the_error_and_change(value, item);
    empty_and_keep_the_allocator(value);
    return {passed + of_the_item.offset, of_the_item.ec};
}

template <byte B, data_item T> constexpr decode_result decode_from(std::span<const B> bytes, T &value)
{
    const cursor<B> end = read(start_at(bytes), value);
    if (!end) [[unlikely]]
        return decode_behind_the_tags_of_self_described_cbor(bytes, value);
    return {place_in(bytes, end), errc{}};
}

template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded,
                                           owning<T, std::vector<B, A>> &destination)
{
    destination.value = T{};
    destination.bytes = std::move(encoded);
    const std::span<const B> bytes{destination.bytes};
    return decode_from(bytes, destination.value);
}

} // namespace detail

namespace structs
{

/// Reads the first data item of `encoded` into `value`. After an error, `value` holds `T{}`.
/// A `std::string` and a `std::vector<std::byte>` get a copy of the bytes. Every `decode` of `cbor::structs`
/// passes tag 55799 of self-described CBOR (RFC 8949, section 3.4.6) at the start of `encoded` and reads the
/// item behind it. An enumeration is read as its underlying type, and every value of that type is taken: the
/// value need not be an enumerator. A `std::chrono::sys_seconds` is tag 1 with an integer, or with a
/// floating-point number that has no fraction, or the extended time of RFC 9581 (tag 1001) with no fraction;
/// a `std::chrono::year_month_day` is tag 100 with the days since 1970-01-01. A `std::chrono::sys_time` of
/// milliseconds, microseconds or nanoseconds is the extended time of RFC 9581 (tag 1001), and a
/// `std::chrono::seconds`, `milliseconds`, `microseconds` or `nanoseconds` is its duration (tag 1002): key 1
/// holds the whole seconds and one of the keys -3 to -18 the fraction; a fraction finer than the type, a
/// timescale that is not UTC, and an unsigned key other than 1 and 13 are errors, and every other negative
/// key and every text key is passed. A `std::variant` takes the alternative that the head of the item
/// selects: its major type, and for a tagged alternative its tag number. An unsigned integer goes to an
/// alternative that holds no negative number before one that does. A variant in which two alternatives take
/// the same head does not compile. A `float` and a `double` also take an integer that they hold exactly, and
/// each other integer is `errc::result_out_of_range`; in a variant they take it where no alternative has an
/// integer type. A count in `encoded` reserves memory only for as many elements as the
/// bytes left can hold at the least size of an element on the wire; so a container of elements that are large
/// in memory and small on the wire, such as a `std::vector` of `std::optional` of a large struct read from
/// nulls, takes that factor more memory than `encoded` has bytes. A `std::unordered_map` and a
/// `std::unordered_set` hash the keys of the peer with their own hash: for input from outside, give them a
/// keyed hash. A container keeps its allocator, also after an error, and gives it to its elements as the
/// standard library does. So a `std::pmr` container takes memory only from its resource, and a resource that
/// is full throws `std::bad_alloc`. The standard library gives no allocator to the member of a struct, to a
/// `std::optional` or to a `std::variant`: a container that `decode` makes inside of one takes its memory
/// from `std::pmr::get_default_resource()`.
template <range_of_bytes R, detail::data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &&encoded, T &value) = delete;

/// Reads the first data item of `encoded` into `value`, which then points into `encoded`. A temporary that
/// owns its bytes does not compile as `encoded`: the view would outlive it.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of the bytes that the view `encoded` points at into `value`, which then points
/// at the same bytes.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Moves `encoded` into `value` and reads its first data item there. The views of the value point into bytes
/// that the value owns.
template <byte B, class A, detail::data_item T>
constexpr const decode_result decode(std::vector<B, A> &&encoded, owning<T, std::vector<B, A>> &value)
{
    return detail::decode_into_owning(std::move(encoded), value);
}

/// Writes `value` to the start of `destination` as one data item in the preferred serialization of RFC 8949,
/// section 4.1: an integer, a length and a floating-point number in the shortest form that keeps the value.
/// So the size of the item depends on the value; a number takes at most the bytes of its type and one more.
/// It throws `std::invalid_argument` for a `std::u8string` whose content is not UTF-8, for a `char8_t`,
/// `char16_t` or `char32_t` that is no single character, for a `std::chrono::year_month_day` that is no date
/// of the calendar and for a `std::variant` that holds no value. `destination` is a contiguous range of bytes
/// of a fixed size that outlives the call, such as a `std::array`, a C array or a `std::span`.
template <detail::output_range_of_bytes R, detail::data_item T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    detail::append(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item in the preferred serialization of RFC 8949, section 4.1:
/// an integer, a length and a floating-point number in the shortest form that keeps the value. So the size of
/// the item depends on the value. It throws `std::invalid_argument` for a
/// `std::u8string` whose content is not UTF-8, for a `char8_t`, `char16_t` or `char32_t` that is no single
/// character, for a `std::chrono::year_month_day` that is no date of the
/// calendar and for a `std::variant` that holds no value. After any exception, also one of the allocator,
/// `destination` holds what it held before. It returns the size of `destination` after the item.
template <byte B, class A, detail::data_item T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
    detail::blocked_sink<B, A> sink{destination};
    detail::append(sink, value);
    sink.flush();
    detail::throw_for_a_wrong_value_in(sink);
    guard.is_kept = true;
    return {destination.size(), errc{}};
}

} // namespace structs

namespace detail
{

template <const auto &value>
inline constexpr std::size_t size_of_the_encoded_item_of = [] {
    std::vector<std::byte> bytes;
    structs::encode(bytes, value);
    return bytes.size();
}();

template <const auto &value>
inline constexpr std::array<std::byte, size_of_the_encoded_item_of<value>> encoded_item_of = [] {
    std::vector<std::byte> bytes;
    structs::encode(bytes, value);
    std::array<std::byte, size_of_the_encoded_item_of<value>> item{};
    std::ranges::copy(bytes, item.begin());
    return item;
}();

} // namespace detail

namespace structs
{

/// Gives the data item of `value` as the compiler made it: a `std::array` of exactly its bytes. They are the
/// bytes that `encode` writes into a destination for `value`: the preferred serialization of RFC 8949,
/// section 4.1, with the keys of each struct in the order of section 4.2.1, so every CBOR decoder reads them.
/// `value` names an object that is usable in constant expressions and has static storage duration: a
/// `constexpr` variable at namespace scope, a `static constexpr` variable of a function, or a member or an
/// element of one. In a header such a variable is `inline constexpr`, so that every translation unit names
/// the same object. A value that `encode` refuses with an exception, such as a `std::chrono::year_month_day`
/// that is no date of the calendar, does not compile. The compiler evaluates the item within its limit of
/// steps for a constant expression, which a value of several kilobytes can pass.
template <const auto &value>
    requires detail::data_item<std::remove_cvref_t<decltype(value)>>
constexpr const std::array<std::byte, detail::size_of_the_encoded_item_of<value>> &encode() noexcept
{
    return detail::encoded_item_of<value>;
}

} // namespace structs
} // namespace cbor

#endif
