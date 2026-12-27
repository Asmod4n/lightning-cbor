// cbor::structs::at_path: the values of a data item that a JSONPath query names (RFC 9535). It reads name and
// index selectors into one value, several paths into several values, and wildcard and slice selectors into a
// call for each item; it refuses every other selector. https://www.rfc-editor.org/rfc/rfc9535
#ifndef CBOR_PATH_HPP
#define CBOR_PATH_HPP

#include "structs.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <tuple>

namespace cbor
{
namespace detail
{

struct segment {
    bool is_a_name;
    std::size_t start_of_the_name;
    std::size_t size_of_the_name;
    std::int64_t index;
    bool takes_an_argument = false;
    bool is_a_slice = false;
    bool has_an_end = false;
    std::int64_t end = 0;
    std::int64_t step = 1;
};

struct path_argument {
    std::int64_t index;
    bool is_in_range;
};

template <class T>
concept index_argument = unsigned_integer<T> || signed_integer<T>;

template <index_argument T> constexpr path_argument as_a_path_argument(T index) noexcept
{
    if (!std::in_range<std::int64_t>(index)) [[unlikely]]
        return {0, false};
    return {static_cast<std::int64_t>(index), true};
}

enum class fault_of_a_path : std::uint8_t {
    none,
    no_root_identifier,
    not_a_segment,
    empty_member_name,
    escape_is_not_read_yet,
    string_has_no_end,
    not_an_integer,
    integer_out_of_range,
    selector_is_not_read_yet,
    slice_with_a_negative_step_is_not_read_yet,
    bracket_has_no_end,
    braces_are_not_empty,
};

constexpr bool is_a_blank(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}
constexpr bool is_a_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}
constexpr bool is_a_name_first(char c) noexcept
{
    const char first_byte_outside_ascii = '\x80';
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
           static_cast<unsigned char>(c) >= static_cast<unsigned char>(first_byte_outside_ascii);
}

inline constexpr std::int64_t greatest_integer_of_a_query = 9007199254740991;
inline constexpr std::int64_t base_of_decimal = 10;

consteval fault_of_a_path parse_segments(std::string_view text, std::span<segment> segments,
                                         std::size_t &count) noexcept
{
    count = 0;
    std::string_view rest = text;
    const auto the_character_was_taken = [&](char character) {
        if (!rest.starts_with(character))
            return false;
        rest.remove_prefix(1);
        return true;
    };
    const auto take_the_characters_that_are = [&](auto wanted) {
        const std::string_view taken{rest.begin(), std::ranges::find_if_not(rest, wanted)};
        rest.remove_prefix(taken.size());
        return taken;
    };
    const auto name_that_was_taken = [&](std::string_view name) {
        return segment{true, text.size() - rest.size() - name.size(), name.size(), 0};
    };
    const auto skip_blanks = [&] { take_the_characters_that_are(is_a_blank); };
    if (!the_character_was_taken('$'))
        return fault_of_a_path::no_root_identifier;
    for (;;) {
        skip_blanks();
        if (rest.empty())
            return fault_of_a_path::none;
        if (count == segments.size())
            return fault_of_a_path::not_a_segment;
        segment &found = segments.subspan(count).front();
        if (the_character_was_taken('.')) {
            if (rest.starts_with('.'))
                return fault_of_a_path::selector_is_not_read_yet;
            if (the_character_was_taken('*')) {
                found = {false, 0, 0, 0};
                found.is_a_slice = true;
            } else {
                const std::string_view name = take_the_characters_that_are(
                    [](char character) { return is_a_name_first(character) || is_a_digit(character); });
                if (name.empty() || is_a_digit(name.front()))
                    return fault_of_a_path::empty_member_name;
                found = name_that_was_taken(name);
            }
        } else if (the_character_was_taken('[')) {
            skip_blanks();
            if (rest.empty())
                return fault_of_a_path::bracket_has_no_end;
            if (rest.starts_with('\'') || rest.starts_with('"')) {
                const char quote = rest.front();
                rest.remove_prefix(1);
                const std::string_view name = take_the_characters_that_are(
                    [quote](char character) { return character != quote && character != '\\'; });
                if (rest.starts_with('\\'))
                    return fault_of_a_path::escape_is_not_read_yet;
                found = name_that_was_taken(name);
                if (!the_character_was_taken(quote))
                    return fault_of_a_path::string_has_no_end;
            } else if (the_character_was_taken('{')) {
                if (!the_character_was_taken('}'))
                    return fault_of_a_path::braces_are_not_empty;
                found = {false, 0, 0, 0, true};
            } else if (the_character_was_taken('*')) {
                found = {false, 0, 0, 0};
                found.is_a_slice = true;
            } else {
                const auto an_integer_starts = [&] {
                    return !rest.empty() && (rest.front() == '-' || is_a_digit(rest.front()));
                };
                const auto read_an_integer = [&](std::int64_t &integer) {
                    const bool is_negative = the_character_was_taken('-');
                    const std::string_view digits = take_the_characters_that_are(is_a_digit);
                    std::int64_t value = 0;
                    for (const char digit : digits) {
                        value = value * base_of_decimal + (digit - '0');
                        if (value > greatest_integer_of_a_query)
                            return fault_of_a_path::integer_out_of_range;
                    }
                    const bool has_a_leading_zero = digits.size() > 1 && digits.starts_with('0');
                    const bool is_minus_zero = is_negative && value == 0;
                    if (digits.empty() || has_a_leading_zero || is_minus_zero)
                        return fault_of_a_path::not_an_integer;
                    integer = is_negative ? -value : value;
                    return fault_of_a_path::none;
                };
                found = {false, 0, 0, 0};
                const bool has_a_first_integer = an_integer_starts();
                if (has_a_first_integer) {
                    const fault_of_a_path fault = read_an_integer(found.index);
                    if (fault != fault_of_a_path::none)
                        return fault;
                    skip_blanks();
                }
                if (the_character_was_taken(':')) {
                    found.is_a_slice = true;
                    skip_blanks();
                    if (an_integer_starts()) {
                        const fault_of_a_path fault = read_an_integer(found.end);
                        if (fault != fault_of_a_path::none)
                            return fault;
                        found.has_an_end = true;
                        skip_blanks();
                    }
                    if (the_character_was_taken(':')) {
                        skip_blanks();
                        if (an_integer_starts()) {
                            const fault_of_a_path fault = read_an_integer(found.step);
                            if (fault != fault_of_a_path::none)
                                return fault;
                        }
                    }
                    if (found.step < 0)
                        return fault_of_a_path::slice_with_a_negative_step_is_not_read_yet;
                } else if (!has_a_first_integer) {
                    return fault_of_a_path::selector_is_not_read_yet;
                }
            }
            skip_blanks();
            if (rest.empty())
                return fault_of_a_path::bracket_has_no_end;
            if (!the_character_was_taken(']'))
                return fault_of_a_path::selector_is_not_read_yet;
        } else {
            return fault_of_a_path::not_a_segment;
        }
        ++count;
    }
}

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

constexpr std::uint64_t count_of_elements_before(std::int64_t index, std::uint64_t count) noexcept
{
    const bool counts_from_the_end = index < 0;
    const std::uint64_t distance = counts_from_the_end ? std::uint64_t{0} - static_cast<std::uint64_t>(index)
                                                       : static_cast<std::uint64_t>(index);
    const bool is_inside = counts_from_the_end ? distance <= count : distance < count;
    if (!is_inside) [[unlikely]]
        return count;
    return counts_from_the_end ? count - distance : distance;
}

template <index_argument T>
constexpr std::uint64_t count_of_elements_before_an_argument(T index, std::uint64_t count) noexcept
{
    if constexpr (std::is_unsigned_v<T>)
        return index < count ? std::uint64_t{index} : count;
    else
        return count_of_elements_before(std::int64_t{index}, count);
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

constexpr std::uint64_t bound_of_a_slice(std::int64_t bound, std::uint64_t count) noexcept
{
    if (bound >= 0)
        return std::min(static_cast<std::uint64_t>(bound), count);
    const std::uint64_t distance = std::uint64_t{0} - static_cast<std::uint64_t>(bound);
    return distance <= count ? count - distance : 0;
}

constexpr std::size_t count_of_arguments_of(std::span<const segment> segments) noexcept
{
    return static_cast<std::size_t>(std::ranges::count_if(segments, &segment::takes_an_argument));
}

template <class Signature> struct parameter_of_the_signature;
template <class R, class A> struct parameter_of_the_signature<std::function<R(A)>> : std::remove_cvref<A> {};
template <class F>
using parameter_of = typename parameter_of_the_signature<decltype(std::function{std::declval<F &>()})>::type;

template <class Signature> struct parameters_of_the_signature;
template <class R, class... A> struct parameters_of_the_signature<std::function<R(A...)>> {
    using type = std::tuple<std::remove_cvref_t<A>...>;
    static constexpr bool each_takes_a_const_value =
        ((!std::is_lvalue_reference_v<A> || std::is_const_v<std::remove_reference_t<A>>) && ...);
};
template <class F>
using signature_of = parameters_of_the_signature<decltype(std::function{std::declval<F &>()})>;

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
            if constexpr (is_the_fields_of_a_selected_item<Leaf>) {
                leaf = Leaf{};
                at = leaf.fill_in_one_pass(std::move(at), encoded);
                if (!at) [[unlikely]] {
                    leaf = Leaf{};
                    const decode_result inside = leaf.fill_by_the_single_reads(encoded.subspan(place));
                    if (inside.ec != errc{}) {
                        report(inside.ec, place + inside.offset);
                        return {};
                    }
                    at = skip_data_items(start_at(encoded.subspan(place)), 1, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                }
            } else {
                at = read(std::move(at), leaf);
                if (!at) [[unlikely]] {
                    const decode_result inside = find_the_error_inside_and_change(leaf, encoded, place);
                    report(inside.ec, inside.offset);
                    return {};
                }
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
    walk_over_plain_cbor<B, parameter_of<F>, F> walk{text, encoded, each};
    const cursor<B> end =
        walk.call_for_each_selected_item(start_at(encoded), segments, arguments, true, false);
    if (!end) [[unlikely]]
        return walk.report.found;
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
        return error;
    }
    return {place, errc{}};
}

} // namespace detail

/// A JSONPath query as a template argument: `cbor::structs::at_path<"$.cars[500].engine.cc">`. A query that
/// this version does not read does not compile.
template <std::size_t N> struct path_expression {
    std::array<char, N> text;
    std::array<detail::segment, N> segments{};
    std::size_t count = 0;
    consteval path_expression(const char (&literal)[N]) : text{std::to_array(literal)}
    {
        const detail::fault_of_a_path fault = detail::parse_segments(view(), segments, count);
        if (fault != detail::fault_of_a_path::none)
            throw fault;
    }
    constexpr std::string_view view() const & noexcept
    {
        return std::string_view{std::span{text}.template first<N - 1>()};
    }
    void view() const && = delete;
    /// The count of indices that a call gives: one for each pair of braces in the query.
    constexpr std::size_t count_of_arguments() const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count_if(steps(), &detail::segment::takes_an_argument));
    }
    /// The count of arguments that the segments before segment `k` take.
    constexpr std::size_t count_of_arguments_before(std::size_t k) const noexcept
    {
        return static_cast<std::size_t>(
            std::ranges::count_if(steps().first(k), &detail::segment::takes_an_argument));
    }
    constexpr std::span<const detail::segment> steps() const & noexcept
    {
        return std::span<const detail::segment>{segments}.first(count);
    }
    void steps() const && = delete;
    /// Whether the query holds a wildcard selector or an array slice selector, and so may name several items.
    constexpr bool selects_several_items() const noexcept
    {
        return std::ranges::any_of(steps(), &detail::segment::is_a_slice);
    }
};

namespace detail
{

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
    std::size_t place_of_the_first = 0;
    if (fill_in_one_pass<paths...>(start_at(bytes), bytes, false, place_of_the_first, values...)) [[likely]]
        return {place_of_the_first, errc{}};
    (empty_and_keep_the_allocator(values), ...);
    return the_single_reads_decide<B, paths...>(bytes, values...);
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
    using fields =
        typename fields_for<paths_inside_a_selected_item<inside...>, typename signature_of<F>::type>::type;
    const auto call = [&](const fields &of_one_item) { std::apply(each, of_one_item.values); };
    return call_for_each_item_at_the_path(first.view(), first.steps(), arguments, bytes, call);
}

} // namespace detail

namespace structs
{

/// Reads the one item that `path` names in the first data item of `encoded` into `value`. A name selects a
/// text key of a map, the first that matches. An index selects an element of an array, from the end when it
/// is negative, and an integer key of a map. A pair of braces in the place of an index, as in
/// `"$.cars[{}].cc"`, takes the index from `indices`, one for each pair in the order of the query, as a
/// replacement field of `std::format` takes its argument; with braces the query is no query of RFC 9535. A
/// count of indices that is not the count of pairs does not compile. After an error, `value` holds `T{}`.
/// After a success, the offset of the result is the place of the item. Bytes after the item are not read.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!path.selects_several_items()) && (!detail::holds_a_view<T>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, T &value, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> &&
                (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, T &value, const Indices... indices) = delete;

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(value), T &value,
                                      const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> && std::ranges::view<R> &&
            std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(value), T &value,
                                      const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// Reads the item that each of several paths names in the first data item of `encoded`, in one pass over the
/// bytes: `cbor::structs::at_path<"$.id", "$.text", "$.user.name">(encoded, id, text, name)`. There are as
/// many values as paths, and each value is filled from its path. The result is the one that `at_path` gives
/// for each path and its value in the order of the paths: the first error ends the call, and every value then
/// holds `T{}`. A value that is a `std::optional` becomes empty where the item of its path is not there; for
/// any other value that is the error `path_not_found`. An item of another kind on the way of a path is an
/// error for every value. Among several paths none holds a wildcard, a slice or a pair of braces, none is the
/// same as another and none is the start of another; such a call does not compile. An array that a path
/// enters with an index from its end is read once for each path. After a success, the offset of the result is
/// the place of the item of the first path, or zero where that item is not there. Bytes after the last item
/// that a path names are not read.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (!(detail::holds_a_view<Ts> || ...))
constexpr const decode_result at_path(const R &encoded, Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// Does not compile: a temporary that owns its bytes ends before the views into it are used.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
                (detail::holds_a_view<Ts> || ...) && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result at_path(const R &&encoded, Ts &...values) = delete;

/// The same read into values of which one or more then point into `encoded`. A temporary that owns its bytes
/// does not compile as `encoded`.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (detail::holds_a_view<Ts> || ...) && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(values), Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (detail::holds_a_view<Ts> || ...) && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(values), Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// Calls `each` once for every item that `path` names in the first data item of `encoded`, in the order of
/// the bytes: `cbor::structs::at_path<"$.cars[*].cc">(encoded, each)`. This form is taken where `path` holds
/// a wildcard selector (a star in brackets or after a dot) or an array slice selector (`start:end:step` in
/// brackets, each part optional, as RFC 9535 section 2.3.4 says; a negative step does not compile). `each`
/// takes one parameter, whose type says as what each item is read; the reference that it gets is valid during
/// the call only, and what `each` returns is ignored. An element that does not hold the item that the rest of
/// `path` names gives no call and no error. An item of another kind than `path` states is an error, where RFC
/// 9535 selects nothing: a selector on an item that is no array, a name on an item that is no map and no
/// array, and an item that is not of the type of the parameter; so a wildcard on a map is an error. A name on
/// an array is an item that is not there. The call ends at the first error, after the calls for the items
/// before it. After a success, the offset of the result is the place of the first array that a selector
/// stands on.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            (!detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
                detail::data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
                detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> &&
                (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same for an `each` whose parameter is a view into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> && std::ranges::view<R> &&
            std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// Calls `each` once for every item that `path` selects, with the items that the further paths name inside
/// that item: `cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.name">(encoded, [&](std::string_view
/// text, std::string_view name) { ... })`. `path` holds a wildcard or a slice, as in the form with one path
/// and a function. `each` takes one parameter for each further path, in their order; the type of a parameter
/// says as what its item is read, and it is a value or a reference to const. One pass over a selected item
/// fills them. An element that does not hold the item that the rest of `path` names gives no call and no
/// error, as in the form with one path. A selected item that does not hold the item of a further path ends
/// the call with `path_not_found`; where the parameter of that path is a `std::optional`, the call is made
/// with an empty one. An item of another kind than a further path or a parameter states is an error. The call
/// ends at the first error, after the calls for the items before it. A parameter that is a view is valid
/// during the call only. The further paths hold no wildcard, no slice and no pair of braces, none is the same
/// as another and none is the start of another. A function object with a call operator that is a template or
/// that is overloaded has no one signature and does not compile.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            (!detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

/// Does not compile: a temporary that owns its bytes ends before the views into it are used.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
                detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
                detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
                (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same calls with parameters of which one or more point into `encoded`.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

/// The same calls from the bytes that the view `encoded` points at.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
            std::ranges::view<R> && std::ranges::borrowed_range<R> &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

} // namespace structs

} // namespace cbor

#endif
