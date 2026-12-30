// The way from the start of a message of cbor::schema to the item that a path names (RFC 9535, section 2).
#ifndef CBOR_DETAIL_SCHEMA_PATH_HPP
#define CBOR_DETAIL_SCHEMA_PATH_HPP

#include "path_expression.hpp"
#include "schema_read.hpp"
#include "schema_skip.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <numeric>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor::detail
{

template <class T, path_expression Path, std::size_t K>
inline constexpr std::size_t index_of_the_member_at_the_segment = [] {
    const std::array<std::string_view, count_of_members<T>> names = names_of_members<T>();
    const segment &step = std::get<K>(Path.segments);
    const std::string_view name{
        std::span<const char>{Path.view()}.subspan(step.start_of_the_name, step.size_of_the_name)};
    return static_cast<std::size_t>(std::ranges::distance(names.begin(), std::ranges::find(names, name)));
}();

template <class Named, class V>
concept is_read_as = std::same_as<Named, V> ||
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
                     std::same_as<filled_in_one_piece<Named>, V> ||
#endif
                     (text_string<Named> && text_string<V> && !is_a_checked_text_string<Named> &&
                      !is_a_checked_text_string<V>) ||
                     (byte_string<Named> && byte_string<V>);

template <class Current, path_expression Path, std::size_t K> struct type_at_the_schema_path {};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && !is_an_optional<Current>)
struct type_at_the_schema_path<Current, Path, K> : std::type_identity<Current> {};
template <class Current, path_expression Path, std::size_t K>
    requires is_an_optional<Current>
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<typename Current::value_type, Path, K> {};
template <structure Current, path_expression Path, std::size_t K>
    requires(K < Path.count && std::get<K>(Path.segments).is_a_name &&
             index_of_the_member_at_the_segment<Current, Path, K> < count_of_members<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>,
                              Path, K + 1> {};
template <class Current, path_expression Path, std::size_t K>
    requires(K < Path.count && !std::get<K>(Path.segments).is_a_name &&
             (is_a_sequence_of_any_count<Current> || is_a_std_array<Current>) && !byte_string<Current> &&
             !byte_string_of_fixed_size<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<std::ranges::range_value_t<Current>, Path, K + 1> {};

template <class L> struct given_by_a_walk : std::type_identity<L> {};
template <text_string L>
    requires(!is_a_checked_text_string<L>)
struct given_by_a_walk<L> : std::type_identity<std::string_view> {};
template <byte_string L> struct given_by_a_walk<L> : std::type_identity<std::span<const std::byte>> {};

template <class F, class Leaf> struct walk_of_a_schema {
    F &each;
    Leaf leaf{};
    std::size_t place_of_the_first_array = 0;
    bool an_array_was_entered = false;
};
template <class V> inline constexpr bool is_a_walk_of_a_schema = false;
template <class F, class Leaf> inline constexpr bool is_a_walk_of_a_schema<walk_of_a_schema<F, Leaf>> = true;

template <path_expression Path, std::size_t K> constexpr bool a_selector_stands_behind_segment() noexcept
{
    return std::ranges::any_of(Path.steps().subspan(K + 1), &segment::is_a_slice);
}

template <class V> constexpr decode_result reset_and_give(V &value, decode_result error)
{
    if constexpr (!is_a_walk_of_a_schema<V>)
        empty_and_keep_the_allocator(value);
    return error;
}

template <bool types_are_checked, bool goes_forward_only, byte B>
constexpr bool the_entry_names_the_start(std::span<const B, size_of_an_offset> entry, std::uint64_t start,
                                         std::size_t least_start) noexcept
{
    return (!types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>()) &&
           (!goes_forward_only || start >= least_start);
}

template <bool types_are_checked, bool goes_forward_only, path_expression Path, std::size_t K, class Current,
          byte B, class V, class Arguments>
CBOR_FLATTEN constexpr decode_result read_at_the_schema_path(std::span<const B> item,
                                                             std::span<const B> encoded,
                                                             const Arguments &arguments, V &value)
{
    static_assert(goes_forward_only == Path.selects_several_items());
    const std::size_t place = encoded.size() - item.size();
    report_of_the_error report;
    if constexpr (K == Path.count && !(is_an_optional<Current> && !is_an_optional<V>)) {
        static_assert(is_read_as<Current, V>,
                      "cbor: the value has the type of the member that the path names");
        const auto read_the_item = [&]() -> decode_result {
            const cursor<B> end = read_schema<types_are_checked>(start_at(item), value, encoded, report);
            if (!end) [[unlikely]]
                return reset_and_give(value, report.found);
            return {goes_forward_only ? place_in(encoded, end) : place, errc{}};
        };
        if constexpr (has_a_fixed_size<Current>) {
            return read_the_item();
        } else {
            every_container_gets_an_allocator<std::conditional_t<goes_forward_only, std::optional<V>, V>>();
            return result_or_not_enough_memory(read_the_item, [&] { empty_and_keep_the_allocator(value); });
        }
    } else if constexpr (is_an_optional<Current>) {
        if (start_at(item).starts_with(initial_byte_of_null)) [[unlikely]]
            return reset_and_give(value, {place, errc::path_not_found});
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K,
                                       typename Current::value_type>(item, encoded, arguments, value);
    } else if constexpr (is_a_pair_or_a_tuple<Current>) {
        static_assert(!std::get<K>(Path.segments).is_a_name,
                      "cbor: an index of the path selects an element of a std::pair or of a std::tuple");
        static_assert(
            !std::get<K>(Path.segments).takes_an_argument && !std::get<K>(Path.segments).is_a_slice,
            "cbor: the index of an element of a std::pair or of a std::tuple is written in the path, "
            "because the type of the element follows from it");
        constexpr std::size_t count_of_the_elements = count_of_members<Current>;
        constexpr std::size_t I =
            std::size_t{count_of_elements_before(std::get<K>(Path.segments).index, count_of_the_elements)};
        static_assert(I < count_of_the_elements,
                      "cbor: the std::pair or the std::tuple has no element at the index of the path");
        cursor<B> next =
            pass_the_heads_or_report<types_are_checked, heads_of<Current>>(start_at(item), encoded, report);
        if (!next) [[unlikely]]
            return reset_and_give(value, report.found);
        [&]<std::size_t... J>(std::index_sequence<J...>) {
            ((next = skip_schema<type_of_member<J, Current>>(std::move(next))), ...);
        }(std::make_index_sequence<I>{});
        if (!next) [[unlikely]]
            return reset_and_give(value, {encoded.size(), errc::unexpected_end});
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1,
                                       type_of_member<I, Current>>(next.remaining_bytes(), encoded, arguments,
                                                                   value);
    } else if constexpr (std::get<K>(Path.segments).is_a_name) {
        static_assert(structure<Current>, "cbor: a name of the path selects a member of a struct");
        constexpr std::size_t I = index_of_the_member_at_the_segment<Current, Path, K>;
        static_assert(I < count_of_members<Current>,
                      "cbor: the struct has no member with the name of the path");
        using M = type_of_member<I, Current>;
        constexpr std::size_t size = size_of_the_fixed_part<Current>();
        constexpr std::size_t offset = offset_of_the_member<Current, I>();
        if (item.size() < size) [[unlikely]]
            return reset_and_give(value, {encoded.size(), errc::unexpected_end});
        if (!starts_with_the_heads<types_are_checked, heads_of<Current>, size>(item)) [[unlikely]]
            return reset_and_give(value, {place, errc::incorrect_type});
        if constexpr (has_a_fixed_size<M>) {
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(
                bytes_from(item, offset), encoded, arguments, value);
        } else {
            const auto entry = part<offset, size_of_an_offset>(item.template first<size>());
            const std::uint64_t start = argument_after_the_head_at<std::uint32_t, 0>(entry);
            if (!the_entry_names_the_start<types_are_checked, goes_forward_only>(entry, start, size))
                [[unlikely]]
                return reset_and_give(value, {place + offset, errc::incorrect_type});
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(
                bytes_from(item, start), encoded, arguments, value);
        }
    } else {
        static_assert(
            (is_a_sequence_of_any_count<Current> || is_a_std_array<Current>) && !byte_string<Current> &&
                !byte_string_of_fixed_size<Current>,
            "cbor: an index or a selector of the path selects from a std::vector, a std::deque, a std::list, "
            "a std::span or a std::array; a byte string has no elements");
        using E = std::ranges::range_value_t<Current>;
        constexpr bool takes_an_argument = std::get<K>(Path.segments).takes_an_argument;
        constexpr bool is_a_slice = std::get<K>(Path.segments).is_a_slice;
        const auto count_before_the_index = [&](std::uint64_t count) -> std::uint64_t {
            if constexpr (takes_an_argument)
                return count_of_elements_before_an_argument(
                    std::get<Path.count_of_arguments_before(K)>(arguments), count);
            else
                return count_of_elements_before(std::get<K>(Path.segments).index, count);
        };
        const auto read_what_the_segment_selects = [&](std::uint64_t count, std::size_t &end_of_the_reads,
                                                       const auto &read_the_element) -> decode_result {
            if constexpr (!is_a_slice) {
                const std::uint64_t before = count_before_the_index(count);
                if (before == count) [[unlikely]]
                    return reset_and_give(value, {place, errc::path_not_found});
                return read_the_element(before, value);
            } else {
                static_assert(is_a_walk_of_a_schema<V>,
                              "cbor: the value of a path with a selector is a function");
                if (!value.an_array_was_entered) {
                    value.an_array_was_entered = true;
                    value.place_of_the_first_array = place;
                }
                const std::uint64_t lower = bound_of_a_slice(std::get<K>(Path.segments).index, count);
                const std::uint64_t upper = std::get<K>(Path.segments).has_an_end
                                                ? bound_of_a_slice(std::get<K>(Path.segments).end, count)
                                                : count;
                const std::uint64_t step = static_cast<std::uint64_t>(std::get<K>(Path.segments).step);
                if (step == 0 || lower >= upper)
                    return {end_of_the_reads, errc{}};
                for (std::uint64_t before = lower;; before += step) {
                    decode_result of_the_element{0, errc{}};
                    if constexpr (a_selector_stands_behind_segment<Path, K>()) {
                        of_the_element = read_the_element(before, value);
                    } else {
                        of_the_element = read_the_element(before, value.leaf);
                        if (of_the_element.ec == errc{}) [[likely]] {
                            if constexpr (is_filled_in_one_piece<std::remove_cvref_t<decltype(value.leaf)>>)
                                value.each(std::as_const(value.leaf.item));
                            else
                                value.each(std::as_const(value.leaf));
                        }
                    }
                    if (of_the_element.ec == errc{}) [[likely]]
                        end_of_the_reads = of_the_element.offset;
                    else if (of_the_element.ec != errc::path_not_found)
                        return of_the_element;
                    if (upper - before <= step)
                        return {end_of_the_reads, errc{}};
                }
            }
        };
        constexpr bool elements_have_one_size = has_a_fixed_size<E>;
        constexpr std::size_t size_of_the_heads = [] {
            if constexpr (has_a_fixed_size<Current>)
                return heads_of<Current>.size();
            else
                return heads_up_to_the_count_of<Current>.size() + sizeof(std::uint32_t);
        }();
        constexpr std::size_t size_of_one = [] {
            if constexpr (elements_have_one_size)
                return size_of_an_element<Current>();
            else
                return size_of_an_offset;
        }();
        std::uint64_t count = 0;
        if constexpr (has_a_fixed_size<Current>) {
            count = std::tuple_size_v<Current>;
            static_assert(std::in_range<std::uint32_t>(std::tuple_size_v<Current>));
            static_assert(
                takes_an_argument || is_a_slice ||
                    count_of_elements_before(std::get<K>(Path.segments).index, std::tuple_size_v<Current>) <
                        std::tuple_size_v<Current>,
                "cbor: the std::array has no element at the index of the path");
            constexpr std::size_t size = encoded_size_of<Current>();
            if (item.size() < size) [[unlikely]]
                return reset_and_give(value, {encoded.size(), errc::unexpected_end});
            if (!starts_with_the_heads<types_are_checked, heads_of<Current>, size>(item)) [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
        } else {
            constexpr auto heads_up_to_the_count = heads_up_to_the_count_of<Current>;
            if (item.size() < size_of_the_heads) [[unlikely]]
                return reset_and_give(value, {encoded.size(), errc::unexpected_end});
            if (!starts_with_the_heads<types_are_checked, heads_up_to_the_count, size_of_the_heads>(item))
                [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
            count = argument_after_the_head_at<std::uint32_t, size_of_the_heads - size_of_an_offset>(
                item.template first<size_of_the_heads>());
        }
        if constexpr (typed_vector<Current>) {
            if (types_are_checked && !the_bytes_hold_whole_elements<E>(count)) [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
            count >>= shift_of_a_typed_array<E>;
        }
        if constexpr (element_of_a_typed_array<E>) {
            static_assert(K + 1 == Path.count,
                          "cbor: an element of a container of numbers is the end of a path");
            static_assert(is_a_slice || std::same_as<E, V>,
                          "cbor: the value has the type of the element that the path names");
        }
        std::size_t end_of_the_reads = place + size_of_the_heads;
        if constexpr (!elements_have_one_size)
            end_of_the_reads = saturating_add(
                place, saturating_cast<std::size_t>(
                           place_of_the_element<size_of_the_heads + size_of_an_offset, size_of_one>(count)));
        return read_what_the_segment_selects(
            count, end_of_the_reads, [&](std::uint64_t before, auto &into) -> decode_result {
                const std::span<const B> at_the_index =
                    bytes_from(item, place_of_the_element<size_of_the_heads, size_of_one>(before));
                if constexpr (elements_have_one_size && !element_of_a_typed_array<E>) {
                    return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                        at_the_index, encoded, arguments, into);
                } else {
                    if (at_the_index.size() < size_of_one) [[unlikely]]
                        return reset_and_give(into, {encoded.size(), errc::unexpected_end});
                    if constexpr (elements_have_one_size) {
                        into = from_little_endian<E>(at_the_index.template first<size_of_one>());
                        return {encoded.size() - at_the_index.size() + (goes_forward_only ? size_of_one : 0),
                                errc{}};
                    } else {
                        const auto entry = at_the_index.template first<size_of_an_offset>();
                        const std::uint64_t start = argument_after_the_head_at<std::uint32_t, 0>(entry);
                        if (!the_entry_names_the_start<types_are_checked, goes_forward_only>(
                                entry, start, end_of_the_reads - place)) [[unlikely]]
                            return reset_and_give(
                                into, {encoded.size() - at_the_index.size(), errc::incorrect_type});
                        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                            bytes_from(item, start), encoded, arguments, into);
                    }
                }
            });
    }
}

template <class T, path_expression Path>
using leaf_of_the_walk = typename given_by_a_walk<typename type_at_the_schema_path<T, Path, 0>::type>::type;

template <class T, auto Path, class F>
concept takes_each_item_of_the_walk = Path.selects_several_items() && requires {
    typename leaf_of_the_walk<T, Path>;
} && std::invocable<F &, const leaf_of_the_walk<T, Path> &>;

template <bool types_are_checked, class T, path_expression Path, byte B, class F, class Arguments>
constexpr decode_result call_for_each_item_at_the_schema_path(std::span<const B> bytes, F &each,
                                                              const Arguments &arguments)
{
    walk_of_a_schema<F, leaf_that_the_walk_fills<F, leaf_of_the_walk<T, Path>>> walk{each};
    const decode_result of_the_walk =
        read_at_the_schema_path<types_are_checked, true, Path, 0, T>(bytes, bytes, arguments, walk);
    if (of_the_walk.ec != errc{}) [[unlikely]]
        return of_the_walk;
    return {walk.place_of_the_first_array, errc{}};
}

template <class Current, path_expression Path, std::size_t K> struct item_at_the_path {};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && has_a_fixed_size<Current>)
struct item_at_the_path<Current, Path, K> : std::type_identity<Current> {
    static constexpr std::size_t place = 0;
};
template <structure Current, path_expression Path, std::size_t K>
    requires(
        K < Path.count && std::get<K>(Path.segments).is_a_name &&
        index_of_the_member_at_the_segment<Current, Path, K> < count_of_members<Current> &&
        has_a_fixed_size<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>> &&
        requires {
            typename item_at_the_path<
                type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                K + 1>::type;
        })
struct item_at_the_path<Current, Path, K>
    : item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                       K + 1> {
    static constexpr std::size_t place =
        offset_of_the_member<Current, index_of_the_member_at_the_segment<Current, Path, K>>() +
        item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                         K + 1>::place;
};
template <class E, std::size_t N, path_expression Path, std::size_t K>
    requires(K < Path.count && !std::get<K>(Path.segments).is_a_name &&
             !std::get<K>(Path.segments).takes_an_argument && !std::get<K>(Path.segments).is_a_slice &&
             !typed_std_array<std::array<E, N>> && !byte_string_of_fixed_size<std::array<E, N>> &&
             count_of_elements_before(std::get<K>(Path.segments).index, N) < N &&
             requires { typename item_at_the_path<E, Path, K + 1>::type; })
struct item_at_the_path<std::array<E, N>, Path, K> : item_at_the_path<E, Path, K + 1> {
    static constexpr std::size_t place =
        offset_of_the_element<std::array<E, N>,
                              std::size_t{count_of_elements_before(std::get<K>(Path.segments).index, N)}>() +
        item_at_the_path<E, Path, K + 1>::place;
};

template <class T, auto Path>
concept names_an_item_of_fixed_place = requires { typename item_at_the_path<T, Path, 0>::type; };

template <class Current, path_expression Path, std::size_t K, std::size_t At, class Give>
constexpr bool visit_the_heads_on_the_way(Give &give) noexcept
{
    if constexpr (K == Path.count) {
        return visit_the_layout<Current, At>(give);
    } else if constexpr (structure<Current>) {
        constexpr std::size_t I = index_of_the_member_at_the_segment<Current, Path, K>;
        return visit_the_heads_of_the_struct<Current, At>(give) &&
               visit_the_heads_on_the_way<type_of_member<I, Current>, Path, K + 1,
                                          At + offset_of_the_member<Current, I>()>(give);
    } else {
        constexpr std::size_t I = std::size_t{
            count_of_elements_before(std::get<K>(Path.segments).index, std::tuple_size_v<Current>)};
        return give(heads_on_the_wire<heads_of<Current>>{}, place_at<At>{}) &&
               visit_the_heads_on_the_way<typename Current::value_type, Path, K + 1,
                                          At + offset_of_the_element<Current, I>()>(give);
    }
}

} // namespace cbor::detail

#endif
