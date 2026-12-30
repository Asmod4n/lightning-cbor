// The walk over plain CBOR to the items that a path or several paths name (RFC 9535, section 2).
// https://www.rfc-editor.org/rfc/rfc9535#section-2
#ifndef CBOR_DETAIL_PATH_WALK_HPP
#define CBOR_DETAIL_PATH_WALK_HPP

#include "path_expression.hpp"
#include "structure.hpp"
#include "variant.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

namespace cbor::detail
{

template <byte B> constexpr bool is_the_name(std::span<const B> key, std::span<const char> name) noexcept
{
    return std::ranges::equal(key, name, [](B from_the_key, char from_the_name) {
        return to_uint8(from_the_key) == static_cast<std::uint8_t>(from_the_name);
    });
}

constexpr bool is_the_integer(const head &key, std::int64_t index) noexcept
{
    if (index >= 0)
        return key.major == major_type::unsigned_integer && key.argument == static_cast<std::uint64_t>(index);
    return key.major == major_type::negative_integer && key.argument == ~static_cast<std::uint64_t>(index);
}

struct found_by_a_follow {
    std::uint64_t pending = 0;
    bool is_absent = false;
};

template <byte B, class Report>
constexpr cursor<B> follow_from(cursor<B> at, std::string_view text, std::span<const segment> segments,
                                std::span<const path_argument> arguments, std::span<const B> encoded,
                                Report &report, bool absent_is_an_outcome, found_by_a_follow &found) noexcept
{
    auto next_argument = arguments.begin();
    for (const segment &step : segments) {
        const path_argument index =
            step.takes_an_argument ? *next_argument++ : path_argument{step.index, true};
        const std::size_t place = place_in(encoded, at);
        head container{};
        at = read_head_or_report(std::move(at), container, encoded, report);
        while (at && container.major == major_type::tag) [[unlikely]]
            at = read_head_or_report(std::move(at), container, encoded, report);
        if (!at) [[unlikely]]
            return {};
        if (container.major == major_type::map) {
            const std::span<const char> name =
                std::span<const char>{text}.subspan(step.start_of_the_name, step.size_of_the_name);
            bool is_found = false;
            for (std::uint64_t pairs_read = 0; pairs_read < container.argument && !is_found; ++pairs_read) {
                const cursor<B> at_the_key = at;
                head key{};
                at = read_head_or_report(std::move(at), key, encoded, report);
                if (!at) [[unlikely]]
                    return {};
                if (key.major == major_type::text_string) {
                    front_and_rest<B> content =
                        split_at_or_report_the_end(std::move(at), key.argument, encoded, report);
                    if (!content.rest()) [[unlikely]]
                        return {};
                    is_found = step.is_a_name && is_the_name(content.front(), name);
                    at = content.rest();
                } else if (key.major == major_type::unsigned_integer ||
                           key.major == major_type::negative_integer) {
                    is_found = !step.is_a_name && index.is_in_range && is_the_integer(key, index.index);
                } else {
                    at = skip_data_items(at_the_key, 1, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                }
                if (!is_found) {
                    at = skip_data_items(std::move(at), 1, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                } else {
                    const std::uint64_t pairs_behind = container.argument - pairs_read - 1;
                    found.pending = saturating_add(found.pending, saturating_add(pairs_behind, pairs_behind));
                }
            }
            if (!is_found) [[unlikely]] {
                if (absent_is_an_outcome) {
                    found.is_absent = true;
                    return at;
                }
                report(errc::path_not_found, place);
                return {};
            }
        } else if (container.major == major_type::array && !step.is_a_name) {
            const std::uint64_t before = index.is_in_range
                                             ? count_of_elements_before(index.index, container.argument)
                                             : container.argument;
            if (before == container.argument && !absent_is_an_outcome) [[unlikely]] {
                report(errc::path_not_found, place);
                return {};
            }
            if (the_count_is_more_than_the_bytes_hold(before, rfc8949::size_of_initial_byte, at.remaining()))
                [[unlikely]] {
                report(errc::unexpected_end, encoded.size());
                return {};
            }
            at = skip_data_items(std::move(at), before, encoded, report);
            if (!at) [[unlikely]]
                return {};
            if (before == container.argument) [[unlikely]] {
                found.is_absent = true;
                return at;
            }
            found.pending = saturating_add(found.pending, container.argument - before - 1);
        } else {
            report(container.major == major_type::array ? errc::path_not_found : errc::incorrect_type, place);
            return {};
        }
    }
    return at;
}

template <byte B, class Report>
constexpr cursor<B> follow(std::string_view text, std::span<const segment> segments,
                           std::span<const path_argument> arguments, std::span<const B> encoded,
                           Report &report) noexcept
{
    found_by_a_follow found;
    return follow_from(start_at(encoded), text, segments, arguments, encoded, report, false, found);
}

template <class Paths, class... Ts> struct fields_of_a_selected_item;
template <class T> inline constexpr bool is_the_fields_of_a_selected_item = false;
template <class Paths, class... Ts>
inline constexpr bool is_the_fields_of_a_selected_item<fields_of_a_selected_item<Paths, Ts...>> = true;

template <byte B, class Leaf, class F> struct walk_over_plain_cbor {
    std::string_view text;
    std::span<const B> encoded;
    F &each;
    Leaf leaf{};
    report_of_the_error report{};
    std::size_t place_of_the_first_array = 0;
    bool an_array_was_entered = false;

    constexpr cursor<B> call_for_each_selected_item(cursor<B> at, std::span<const segment> segments,
                                                    std::span<const path_argument> arguments,
                                                    bool is_the_root, bool passes_the_rest)
    {
        const std::size_t before_the_slice = static_cast<std::size_t>(
            std::ranges::distance(segments.begin(), std::ranges::find_if(segments, &segment::is_a_slice)));
        const std::span<const segment> to_the_array = segments.first(before_the_slice);
        const std::size_t arguments_to_the_array = count_of_arguments_of(to_the_array);
        found_by_a_follow found;
        at = follow_from(std::move(at), text, to_the_array, arguments.first(arguments_to_the_array), encoded,
                         report, !is_the_root, found);
        if (!at) [[unlikely]]
            return {};
        if (found.is_absent)
            return skip_data_items(std::move(at), found.pending, encoded, report);
        if (before_the_slice == segments.size()) {
            const std::size_t place = place_in(encoded, at);
            const decode_result of_the_leaf = result_or_not_enough_memory(
                [&]() -> decode_result {
                    if constexpr (is_the_fields_of_a_selected_item<Leaf>) {
                        leaf = Leaf{};
                        at = leaf.fill_in_one_pass(std::move(at), encoded);
                        if (!at) [[unlikely]] {
                            leaf = Leaf{};
                            const decode_result inside =
                                leaf.fill_by_the_single_reads(encoded.subspan(place));
                            if (inside.ec == errc::not_enough_memory)
                                return inside;
                            if (inside.ec != errc{})
                                return {place + inside.offset, inside.ec};
                            at = skip_data_items(start_at(encoded.subspan(place)), 1, encoded, report);
                            return report.found;
                        }
                    } else {
                        at = read(std::move(at), leaf);
                        if (!at) [[unlikely]]
                            return find_the_error_inside_and_change(leaf, encoded, place);
                    }
                    return {place, errc{}};
                },
                [] {});
            if (of_the_leaf.ec != errc{}) [[unlikely]] {
                report(of_the_leaf.ec, of_the_leaf.offset);
                return {};
            }
            each(std::as_const(leaf));
            return skip_data_items(std::move(at), found.pending, encoded, report);
        }
        const std::size_t place = place_in(encoded, at);
        head container{};
        at = read_head_or_report(std::move(at), container, encoded, report);
        while (at && container.major == major_type::tag) [[unlikely]]
            at = read_head_or_report(std::move(at), container, encoded, report);
        if (!at) [[unlikely]]
            return {};
        if (container.major != major_type::array) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
        if (!an_array_was_entered) {
            an_array_was_entered = true;
            place_of_the_first_array = place;
        }
        const segment &slice = segments.subspan(before_the_slice).front();
        const std::uint64_t count = container.argument;
        const std::uint64_t lower = bound_of_a_slice(slice.index, count);
        const std::uint64_t upper = slice.has_an_end ? bound_of_a_slice(slice.end, count) : count;
        const std::uint64_t step = static_cast<std::uint64_t>(slice.step);
        const std::span<const segment> inside = segments.subspan(before_the_slice + 1);
        const std::span<const path_argument> arguments_inside = arguments.subspan(arguments_to_the_array);
        std::uint64_t elements_passed = 0;
        if (step != 0 && lower < upper) {
            at = skip_data_items(std::move(at), lower, encoded, report);
            for (std::uint64_t index = lower; at;) {
                at = call_for_each_selected_item(std::move(at), inside, arguments_inside, false, true);
                elements_passed = index + 1;
                if (!at || upper - elements_passed < step) [[unlikely]]
                    break;
                at = skip_data_items(std::move(at), step - 1, encoded, report);
                index += step;
            }
            if (!at) [[unlikely]]
                return {};
        }
        if (!passes_the_rest)
            return at;
        return skip_data_items(std::move(at), saturating_add(count - elements_passed, found.pending), encoded,
                               report);
    }
};

template <byte B, class F>
constexpr decode_result
call_for_each_item_at_the_path(std::string_view text, std::span<const segment> segments,
                               std::span<const path_argument> arguments, std::span<const B> encoded, F &each)
{
    if (encoded.empty()) [[unlikely]]
        return {0, errc::unexpected_end};
    every_container_gets_an_allocator<std::optional<parameter_of<F>>>();
    walk_over_plain_cbor<B, parameter_of<F>, F> walk{text, encoded, each};
    const cursor<B> end =
        walk.call_for_each_selected_item(start_at(encoded), segments, arguments, true, false);
    if (!end) [[unlikely]]
        return name_a_shared_value(encoded, walk.report.found);
    return {walk.place_of_the_first_array, errc{}};
}

template <byte B, data_item T>
CBOR_COLD constexpr decode_result
find_the_error_at_the_path_and_change(T &value, std::string_view text, std::span<const segment> segments,
                                      std::span<const path_argument> arguments, std::span<const B> encoded)
{
    report_of_the_error report;
    const cursor<B> at = follow(text, segments, arguments, encoded, report);
    if (!at)
        return report.found;
    return find_the_error_inside_and_change(value, encoded, place_in(encoded, at));
}

template <byte B, data_item T>
constexpr decode_result read_at_the_path(std::string_view text, std::span<const segment> segments,
                                         std::span<const path_argument> arguments, std::span<const B> encoded,
                                         T &value)
{
    every_container_gets_an_allocator<T>();
    return result_or_not_enough_memory(
        [&]() -> decode_result {
            no_report report;
            cursor<B> at = follow(text, segments, arguments, encoded, report);
            const std::size_t place = place_in(encoded, at);
            const cursor<B> end = at ? read(std::move(at), value) : cursor<B>{};
            if (!end) [[unlikely]] {
                empty_and_keep_the_allocator(value);
                const decode_result error =
                    find_the_error_at_the_path_and_change(value, text, segments, arguments, encoded);
                empty_and_keep_the_allocator(value);
                if constexpr (optional_item<T>) {
                    if (error.ec == errc::path_not_found)
                        return {0, errc{}};
                }
                return name_a_shared_value(encoded, error);
            }
            return {place, errc{}};
        },
        [&] { empty_and_keep_the_allocator(value); });
}

inline constexpr std::size_t greatest_count_of_segments_at_run_time = 32;

template <byte B, data_item T>
constexpr decode_result parse_the_path_and_read(std::string_view path, std::span<const B> encoded, T &value)
{
    std::array<segment, greatest_count_of_segments_at_run_time> segments{};
    std::size_t count = 0;
    std::string_view rest;
    const fault_of_a_path fault =
        parse_segments(path, selectors_that_are_read::name_and_index, segments, count, rest);
    if (fault != fault_of_a_path::none) [[unlikely]] {
        empty_and_keep_the_allocator(value);
        return {path.size() - rest.size(),
                fault == fault_of_a_path::too_many_segments ? errc::nested_too_deep : errc::not_valid_path};
    }
    return read_at_the_path(path, std::span<const segment>{segments}.first(count),
                            std::span<const path_argument>{}, encoded, value);
}

inline constexpr std::size_t no_place_in_the_tree = std::numeric_limits<std::size_t>::max();

enum class fault_of_several_paths : std::uint8_t {
    none,
    a_path_selects_several_items,
    a_path_takes_an_argument,
    two_paths_name_the_same_item,
    a_path_is_the_start_of_another,
    a_path_names_the_root
};

struct child_of_a_node {
    bool is_a_name = false;
    std::size_t path_with_the_name = 0;
    std::size_t start_of_the_name = 0;
    std::size_t size_of_the_name = 0;
    std::int64_t index = 0;
    std::size_t node = no_place_in_the_tree;
    std::size_t destination = no_place_in_the_tree;
};

template <std::size_t Paths> struct node_of_several_paths {
    std::array<child_of_a_node, Paths> children{};
    std::size_t count = 0;
};

template <std::size_t Nodes, std::size_t Paths> struct tree_of_several_paths {
    std::array<node_of_several_paths<Paths>, Nodes> nodes{};
    std::size_t count = 1;
    fault_of_several_paths fault = fault_of_several_paths::none;
};

constexpr bool is_the_same_selector(const child_of_a_node &child, std::string_view text_of_the_child,
                                    const segment &step, std::string_view text_of_the_step) noexcept
{
    if (child.is_a_name != step.is_a_name)
        return false;
    if (!step.is_a_name)
        return child.index == step.index;
    return text_of_the_child.substr(child.start_of_the_name, child.size_of_the_name) ==
           text_of_the_step.substr(step.start_of_the_name, step.size_of_the_name);
}

template <path_expression... paths>
inline constexpr auto tree_of_the_paths = [] {
    constexpr std::size_t count_of_paths = sizeof...(paths);
    constexpr std::size_t count_of_segments = (paths.count + ...);
    tree_of_several_paths<1 + count_of_segments, count_of_paths> tree{};
    const std::array<std::string_view, count_of_paths> texts{paths.view()...};
    const std::array<std::span<const segment>, count_of_paths> steps{paths.steps()...};
    for (std::size_t path = 0; path < count_of_paths && tree.fault == fault_of_several_paths::none; ++path) {
        const std::span<const segment> of_the_path = element_at(steps, path);
        if (of_the_path.empty())
            tree.fault = fault_of_several_paths::a_path_names_the_root;
        std::size_t node = 0;
        for (std::size_t k = 0; k < of_the_path.size() && tree.fault == fault_of_several_paths::none; ++k) {
            const segment &step = element_at(of_the_path, k);
            const bool is_the_last = k + 1 == of_the_path.size();
            if (step.is_a_slice) {
                tree.fault = fault_of_several_paths::a_path_selects_several_items;
            } else if (step.takes_an_argument) {
                tree.fault = fault_of_several_paths::a_path_takes_an_argument;
            } else {
                auto &here = element_at(tree.nodes, node);
                const auto found = std::ranges::find_if(
                    std::span{here.children}.first(here.count), [&](const child_of_a_node &child) {
                        return is_the_same_selector(child, element_at(texts, child.path_with_the_name), step,
                                                    element_at(texts, path));
                    });
                if (found != std::span{here.children}.first(here.count).end()) {
                    const child_of_a_node &child = *found;
                    if (is_the_last && child.destination != no_place_in_the_tree)
                        tree.fault = fault_of_several_paths::two_paths_name_the_same_item;
                    else if (is_the_last || child.destination != no_place_in_the_tree)
                        tree.fault = fault_of_several_paths::a_path_is_the_start_of_another;
                    else
                        node = child.node;
                } else {
                    child_of_a_node &child = element_at(here.children, here.count++);
                    child.is_a_name = step.is_a_name;
                    child.path_with_the_name = path;
                    child.start_of_the_name = step.start_of_the_name;
                    child.size_of_the_name = step.size_of_the_name;
                    child.index = step.index;
                    if (is_the_last) {
                        child.destination = path;
                    } else {
                        child.node = tree.count++;
                        node = child.node;
                    }
                }
            }
        }
    }
    return tree;
}();

template <byte B, const auto &tree, std::size_t Paths, class... Ts> struct walk_of_several_paths {
    std::span<const B> encoded;
    std::array<std::string_view, Paths> texts;
    std::tuple<Ts &...> destinations;
    std::array<bool, Paths> is_filled{};
    std::array<std::size_t, Paths> place_of{};
    std::size_t count_of_open_destinations = Paths;
    bool passes_the_whole_item = false;

    template <std::size_t I> constexpr cursor<B> read_the_destination(cursor<B> at)
    {
        std::get<I>(place_of) = place_in(encoded, at);
        at = read(std::move(at), std::get<I>(destinations));
        std::get<I>(is_filled) = bool{at};
        if (at)
            --count_of_open_destinations;
        return at;
    }

    constexpr cursor<B> take_the_child(cursor<B> at, const child_of_a_node &child)
    {
        if (child.destination != no_place_in_the_tree) {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                std::ignore =
                    ((child.destination == I ? (at = read_the_destination<I>(std::move(at)), true) : false) ||
                     ...);
            }(std::index_sequence_for<Ts...>{});
            return at;
        }
        [&]<std::size_t... K>(std::index_sequence<K...>) {
            std::ignore = ((child.node == K ? (at = pass_the_node<K>(std::move(at)), true) : false) || ...);
        }(std::make_index_sequence<tree.count>{});
        return at;
    }

    template <std::size_t Node> constexpr cursor<B> pass_the_node(cursor<B> at)
    {
        const node_of_several_paths<Paths> &node = std::get<Node>(tree.nodes);
        const std::span<const child_of_a_node> children = std::span{node.children}.first(node.count);
        no_report report;
        head container{};
        at = read_head(std::move(at), container);
        while (at && container.major == major_type::tag) [[unlikely]]
            at = read_head(std::move(at), container);
        if (!at) [[unlikely]]
            return {};
        std::array<bool, Paths> is_found{};
        if (container.major == major_type::map) {
            for (std::uint64_t pairs_read = 0; pairs_read < container.argument; ++pairs_read) {
                const cursor<B> at_the_key = at;
                head key{};
                at = read_head(std::move(at), key);
                if (!at) [[unlikely]]
                    return {};
                std::size_t matched = no_place_in_the_tree;
                if (key.major == major_type::text_string) {
                    front_and_rest<B> content = split_at(std::move(at), key.argument);
                    if (!content.rest()) [[unlikely]]
                        return {};
                    for (std::size_t c = 0; c < children.size() && matched == no_place_in_the_tree; ++c) {
                        const child_of_a_node &child = element_at(children, c);
                        if (!element_at(is_found, c) && child.is_a_name &&
                            is_the_name(
                                content.front(),
                                std::span<const char>{element_at(texts, child.path_with_the_name)}.subspan(
                                    child.start_of_the_name, child.size_of_the_name)))
                            matched = c;
                    }
                    at = content.rest();
                } else if (key.major == major_type::unsigned_integer ||
                           key.major == major_type::negative_integer) {
                    for (std::size_t c = 0; c < children.size() && matched == no_place_in_the_tree; ++c) {
                        const child_of_a_node &child = element_at(children, c);
                        if (!element_at(is_found, c) && !child.is_a_name && is_the_integer(key, child.index))
                            matched = c;
                    }
                } else {
                    at = skip_data_items(at_the_key, 1, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                }
                if (matched == no_place_in_the_tree) {
                    at = skip_data_items(std::move(at), 1, encoded, report);
                } else {
                    element_at(is_found, matched) = true;
                    at = take_the_child(std::move(at), element_at(children, matched));
                }
                if (!at) [[unlikely]]
                    return {};
                if (count_of_open_destinations == 0 && !passes_the_whole_item)
                    return at;
            }
            return at;
        }
        if (container.major == major_type::array) {
            for (const child_of_a_node &child : children)
                if (!child.is_a_name && child.index < 0) [[unlikely]]
                    return {};
            std::uint64_t elements_passed = 0;
            for (;;) {
                std::size_t next = no_place_in_the_tree;
                for (std::size_t c = 0; c < children.size(); ++c) {
                    const child_of_a_node &child = element_at(children, c);
                    if (!element_at(is_found, c) && !child.is_a_name &&
                        (next == no_place_in_the_tree || child.index < element_at(children, next).index))
                        next = c;
                }
                if (next == no_place_in_the_tree)
                    break;
                element_at(is_found, next) = true;
                const child_of_a_node &child = element_at(children, next);
                const auto place_of_the_element = static_cast<std::uint64_t>(child.index);
                if (place_of_the_element >= container.argument)
                    continue;
                const std::uint64_t between = place_of_the_element - elements_passed;
                if (the_count_is_more_than_the_bytes_hold(between, rfc8949::size_of_initial_byte,
                                                          at.remaining())) [[unlikely]]
                    return {};
                at = skip_data_items(std::move(at), between, encoded, report);
                if (!at) [[unlikely]]
                    return {};
                at = take_the_child(std::move(at), child);
                if (!at) [[unlikely]]
                    return {};
                if (count_of_open_destinations == 0 && !passes_the_whole_item)
                    return at;
                elements_passed = place_of_the_element + 1;
            }
            const std::uint64_t behind = container.argument - elements_passed;
            if (the_count_is_more_than_the_bytes_hold(behind, rfc8949::size_of_initial_byte, at.remaining()))
                [[unlikely]]
                return {};
            return skip_data_items(std::move(at), behind, encoded, report);
        }
        return {};
    }
};

template <byte B, path_expression... paths, class... Ts>
CBOR_COLD constexpr decode_result the_single_reads_decide(std::span<const B> encoded, Ts &...values)
{
    decode_result of_the_first{0, errc{}};
    decode_result found{0, errc{}};
    bool is_the_first = true;
    const auto read_one = [&]<path_expression path, class T>(T &value) {
        if (found.ec != errc{})
            return;
        const decode_result one =
            read_at_the_path(path.view(), path.steps(), std::span<const path_argument>{}, encoded, value);
        if (one.ec != errc{})
            found = one;
        else if (is_the_first)
            of_the_first = one;
        is_the_first = false;
    };
    (read_one.template operator()<paths>(values), ...);
    if (found.ec != errc{}) {
        (empty_and_keep_the_allocator(values), ...);
        return found;
    }
    return of_the_first;
}

template <path_expression... paths> constexpr void the_paths_stand_together() noexcept
{
    constexpr const auto &tree = tree_of_the_paths<paths...>;
    static_assert(tree.fault != fault_of_several_paths::a_path_selects_several_items,
                  "cbor: among several paths no path holds a wildcard or a slice");
    static_assert(tree.fault != fault_of_several_paths::a_path_takes_an_argument,
                  "cbor: among several paths no path takes an index from an argument");
    static_assert(tree.fault != fault_of_several_paths::two_paths_name_the_same_item,
                  "cbor: two of the paths name the same item");
    static_assert(tree.fault != fault_of_several_paths::a_path_is_the_start_of_another,
                  "cbor: one of the paths is the start of another");
    static_assert(tree.fault != fault_of_several_paths::a_path_names_the_root,
                  "cbor: among several paths no path names the root");
}

template <path_expression... paths, byte B, class... Ts>
constexpr cursor<B> fill_in_one_pass(cursor<B> at, std::span<const B> encoded, bool passes_the_whole_item,
                                     std::size_t &place_of_the_first, Ts &...values)
{
    constexpr const auto &tree = tree_of_the_paths<paths...>;
    constexpr std::size_t count = sizeof...(Ts);
    walk_of_several_paths<B, tree, count, Ts...> walk{encoded, {paths.view()...}, std::tie(values...)};
    walk.passes_the_whole_item = passes_the_whole_item;
    cursor<B> end = walk.template pass_the_node<0>(std::move(at));
    const bool every_value_is_settled = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return bool{end} && ((std::get<I>(walk.is_filled) || optional_item<Ts>) && ...);
    }(std::index_sequence_for<Ts...>{});
    if (!every_value_is_settled) [[unlikely]]
        return {};
    const auto empty_the_absent = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (optional_item<std::tuple_element_t<I, std::tuple<Ts...>>>) {
            if (!std::get<I>(walk.is_filled))
                std::get<I>(walk.destinations).reset();
        }
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (empty_the_absent(std::in_place_index<I>), ...);
    }(std::index_sequence_for<Ts...>{});
    place_of_the_first = walk.is_filled.front() ? walk.place_of.front() : 0;
    return end;
}

template <path_expression... paths, byte B, class... Ts>
constexpr decode_result read_at_several_paths(std::span<const B> bytes, Ts &...values)
{
    the_paths_stand_together<paths...>();
    (every_container_gets_an_allocator<Ts>(), ...);
    return result_or_not_enough_memory(
        [&]() -> decode_result {
            std::size_t place_of_the_first = 0;
            if (fill_in_one_pass<paths...>(start_at(bytes), bytes, false, place_of_the_first, values...))
                [[likely]]
                return {place_of_the_first, errc{}};
            (empty_and_keep_the_allocator(values), ...);
            return the_single_reads_decide<B, paths...>(bytes, values...);
        },
        [&] { (empty_and_keep_the_allocator(values), ...); });
}

template <path_expression... paths> struct paths_inside_a_selected_item {};

template <path_expression... paths, class... Ts>
struct fields_of_a_selected_item<paths_inside_a_selected_item<paths...>, Ts...> {
    std::tuple<Ts...> values{};
    template <byte B> constexpr cursor<B> fill_in_one_pass(cursor<B> at, std::span<const B> encoded)
    {
        std::size_t place_of_the_first = 0;
        return std::apply(
            [&](Ts &...value) {
                return detail::fill_in_one_pass<paths...>(std::move(at), encoded, true, place_of_the_first,
                                                          value...);
            },
            values);
    }
    template <byte B> constexpr decode_result fill_by_the_single_reads(std::span<const B> from_the_item)
    {
        return std::apply(
            [&](Ts &...value) { return the_single_reads_decide<B, paths...>(from_the_item, value...); },
            values);
    }
};

template <class Paths, class Parameters> struct fields_for;
template <class Paths, class... Ts> struct fields_for<Paths, std::tuple<Ts...>> {
    using type = fields_of_a_selected_item<Paths, Ts...>;
};

template <class Parameters> inline constexpr bool each_is_a_data_item = false;
template <class... Ts> inline constexpr bool each_is_a_data_item<std::tuple<Ts...>> = (data_item<Ts> && ...);
template <class Parameters> inline constexpr bool one_holds_a_view = false;
template <class... Ts> inline constexpr bool one_holds_a_view<std::tuple<Ts...>> = (holds_a_view<Ts> || ...);

template <class F, std::size_t Count>
concept takes_an_item_for_each_path =
    requires { typename signature_of<F>::type; } &&
    std::tuple_size_v<typename signature_of<F>::type> == Count &&
    each_is_a_data_item<typename signature_of<F>::type> && signature_of<F>::each_takes_a_const_value;

template <path_expression first, path_expression... inside, byte B, class F>
constexpr decode_result call_for_the_fields_of_each_item(std::span<const path_argument> arguments,
                                                         std::span<const B> bytes, F &each)
{
    the_paths_stand_together<inside...>();
    every_container_gets_an_allocator<std::optional<typename signature_of<F>::type>>();
    using fields =
        typename fields_for<paths_inside_a_selected_item<inside...>, typename signature_of<F>::type>::type;
    const auto call = [&](const fields &of_one_item) { std::apply(each, of_one_item.values); };
    return call_for_each_item_at_the_path(first.view(), first.steps(), arguments, bytes, call);
}

} // namespace cbor::detail

#endif
