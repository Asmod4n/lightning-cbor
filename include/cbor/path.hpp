// cbor::at_path: one value of a data item, named by a JSONPath query that selects one place (RFC 9535).
// This version reads the name segments and the index segments of a query; it refuses every other selector.
// https://www.rfc-editor.org/rfc/rfc9535
#ifndef CBOR_PATH_HPP
#define CBOR_PATH_HPP

#include "structs.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace cbor
{
namespace detail
{

struct segment {
    bool is_a_name;
    std::size_t start_of_the_name;
    std::size_t size_of_the_name;
    std::int64_t index;
    // The index comes from an argument of the call: the query holds a pair of braces in its place.
    bool takes_an_argument = false;
};

// An index that a call gives at run time. An integer that an int64 does not hold names no element.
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

// RFC 9535 section 2.1: an integer of a query lies within the range of exact integers of I-JSON.
inline constexpr std::int64_t greatest_integer_of_a_query = 9007199254740991;
inline constexpr std::int64_t base_of_decimal = 10;

constexpr fault_of_a_path parse_segments(std::string_view text, std::span<segment> segments,
                                         std::size_t &count) noexcept
{
    count = 0;
    if (text.empty() || text.front() != '$')
        return fault_of_a_path::no_root_identifier;
    std::size_t at = 1;
    const auto skip_blanks = [&] {
        while (at < text.size() && is_a_blank(text[at]))
            ++at;
    };
    for (;;) {
        skip_blanks();
        if (at == text.size())
            return fault_of_a_path::none;
        if (count == segments.size())
            return fault_of_a_path::not_a_segment;
        segment &found = segments[count];
        if (text[at] == '.') {
            ++at;
            const std::size_t start = at;
            if (at < text.size() && (text[at] == '*' || text[at] == '.'))
                return fault_of_a_path::selector_is_not_read_yet;
            if (at == text.size() || !is_a_name_first(text[at]))
                return fault_of_a_path::empty_member_name;
            while (at < text.size() && (is_a_name_first(text[at]) || is_a_digit(text[at])))
                ++at;
            found = {true, start, at - start, 0};
        } else if (text[at] == '[') {
            ++at;
            skip_blanks();
            if (at == text.size())
                return fault_of_a_path::bracket_has_no_end;
            if (text[at] == '\'' || text[at] == '"') {
                const char quote = text[at];
                const std::size_t start = ++at;
                while (at < text.size() && text[at] != quote) {
                    if (text[at] == '\\')
                        return fault_of_a_path::escape_is_not_read_yet;
                    ++at;
                }
                if (at == text.size())
                    return fault_of_a_path::string_has_no_end;
                found = {true, start, at - start, 0};
                ++at;
            } else if (text[at] == '{') {
                ++at;
                if (at == text.size() || text[at] != '}')
                    return fault_of_a_path::braces_are_not_empty;
                ++at;
                found = {false, 0, 0, 0, true};
            } else if (text[at] == '-' || is_a_digit(text[at])) {
                const bool is_negative = text[at] == '-';
                if (is_negative)
                    ++at;
                const std::size_t start = at;
                std::int64_t value = 0;
                while (at < text.size() && is_a_digit(text[at])) {
                    value = value * base_of_decimal + (text[at] - '0');
                    if (value > greatest_integer_of_a_query)
                        return fault_of_a_path::integer_out_of_range;
                    ++at;
                }
                const bool has_a_leading_zero = at - start > 1 && text[start] == '0';
                const bool is_minus_zero = is_negative && value == 0;
                if (at == start || has_a_leading_zero || is_minus_zero)
                    return fault_of_a_path::not_an_integer;
                found = {false, 0, 0, is_negative ? -value : value};
            } else {
                return fault_of_a_path::selector_is_not_read_yet;
            }
            skip_blanks();
            if (at == text.size())
                return fault_of_a_path::bracket_has_no_end;
            if (text[at] != ']')
                return fault_of_a_path::selector_is_not_read_yet;
            ++at;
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
    return key.major == major_type::negative_integer && key.argument == static_cast<std::uint64_t>(~index);
}

// RFC 9535 section 2.3.3.2: a negative index counts from the end of the array. Gives `count` for an index
// that names no element.
constexpr std::uint64_t count_of_elements_before(std::int64_t index, std::uint64_t count) noexcept
{
    const bool counts_from_the_end = index < 0;
    // The negation of an unsigned number is defined for every value, also for the least int64.
    const std::uint64_t distance = counts_from_the_end ? std::uint64_t{0} - static_cast<std::uint64_t>(index)
                                                       : static_cast<std::uint64_t>(index);
    const bool is_inside = counts_from_the_end ? distance <= count : distance < count;
    if (!is_inside) [[unlikely]]
        return count;
    return counts_from_the_end ? count - distance : distance;
}

// The same for an index that a call gives. An index of an unsigned type counts from the start only, so one
// compare with the count answers it.
template <index_argument T> constexpr std::uint64_t count_of_elements_before_an_argument(T index, std::uint64_t count) noexcept
{
    if constexpr (std::is_unsigned_v<T>)
        return index < count ? std::uint64_t{index} : count;
    else
        return count_of_elements_before(std::int64_t{index}, count);
}

// Follows the segments from the root to the one item that they name, and gives the cursor at that item.
template <byte B, class Report>
constexpr cursor<B> follow(std::string_view text, std::span<const segment> segments,
                           std::span<const path_argument> arguments, std::span<const B> encoded,
                           Report &report) noexcept
{
    cursor<B> at = start_at(encoded);
    auto next_argument = arguments.begin();
    for (const segment &step : segments) {
        const path_argument index = step.takes_an_argument ? *next_argument++ : path_argument{step.index, true};
        const std::size_t place = encoded.size() - at.remaining();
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
                head key{};
                at = read_head_or_report(std::move(at), key, encoded, report);
                if (!at) [[unlikely]]
                    return {};
                if (key.major == major_type::text_string) {
                    front_and_rest<B> content = split_at(std::move(at), key.argument);
                    if (!content.rest) [[unlikely]] {
                        report(errc::unexpected_end, encoded.size());
                        return {};
                    }
                    is_found = step.is_a_name && is_the_name(content.front, name);
                    at = std::move(content.rest);
                } else if (key.major == major_type::unsigned_integer || key.major == major_type::negative_integer) {
                    is_found = !step.is_a_name && index.is_in_range && is_the_integer(key, index.index);
                } else {
                    at = skip_the_rest_of_the_item(std::move(at), key, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                }
                if (!is_found) {
                    at = skip_data_items(std::move(at), 1, encoded, report);
                    if (!at) [[unlikely]]
                        return {};
                }
            }
            if (!is_found) [[unlikely]] {
                report(errc::path_not_found, place);
                return {};
            }
        } else if (container.major == major_type::array && !step.is_a_name) {
            const std::uint64_t before =
                index.is_in_range ? count_of_elements_before(index.index, container.argument) : container.argument;
            if (before == container.argument) [[unlikely]] {
                report(errc::path_not_found, place);
                return {};
            }
            if (before > at.remaining()) [[unlikely]] {
                report(errc::unexpected_end, encoded.size());
                return {};
            }
            at = skip_data_items(std::move(at), before, encoded, report);
            if (!at) [[unlikely]]
                return {};
        } else {
            report(container.major == major_type::array ? errc::path_not_found : errc::incorrect_type, place);
            return {};
        }
    }
    return at;
}

template <byte B, data_item T>
[[gnu::cold]] constexpr decode_result find_the_error_at_the_path(std::string_view text,
                                                                 std::span<const segment> segments,
                                                                 std::span<const path_argument> arguments,
                                                                 std::span<const B> encoded)
{
    report_of_the_error report;
    const cursor<B> at = follow(text, segments, arguments, encoded, report);
    if (!at)
        return report.found;
    return find_the_error_inside<T>(encoded, encoded.size() - at.remaining());
}

template <byte B, data_item T>
constexpr decode_result read_at_the_path(std::string_view text, std::span<const segment> segments,
                                         std::span<const path_argument> arguments, std::span<const B> encoded,
                                         T &value)
{
    no_report report;
    cursor<B> at = follow(text, segments, arguments, encoded, report);
    const std::size_t place = encoded.size() - at.remaining();
    const cursor<B> end = at ? read(std::move(at), value) : cursor<B>{};
    if (!end) [[unlikely]] {
        value = T{};
        return find_the_error_at_the_path<B, T>(text, segments, arguments, encoded);
    }
    return {place, errc{}};
}

}

/// A JSONPath query as a template argument: `cbor::at_path<"$.cars[500].engine.cc">`. A query that this
/// version does not read does not compile.
template <std::size_t N> struct path_expression {
    char text[N]{};
    std::array<detail::segment, N> segments{};
    std::size_t count = 0;
    consteval path_expression(const char (&literal)[N])
    {
        std::ranges::copy(literal, text);
        const detail::fault_of_a_path fault =
            detail::parse_segments(std::string_view{literal, N - 1}, segments, count);
        if (fault != detail::fault_of_a_path::none)
            throw fault;
    }
    constexpr std::string_view view() const noexcept { return std::string_view{text, N - 1}; }
    /// The count of indices that a call gives: one for each pair of braces in the query.
    constexpr std::size_t count_of_arguments() const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count_if(steps(), &detail::segment::takes_an_argument));
    }
    /// The count of arguments that the segments before segment `k` take.
    constexpr std::size_t count_of_arguments_before(std::size_t k) const noexcept
    {
        return static_cast<std::size_t>(std::ranges::count_if(steps().first(k), &detail::segment::takes_an_argument));
    }
    constexpr std::span<const detail::segment> steps() const noexcept
    {
        return std::span<const detail::segment>{segments}.first(count);
    }
};

/// Reads the one item that `path` names in the first data item of `encoded` into `value`. A name selects a
/// text key of a map, the first that matches. An index selects an element of an array, from the end when it
/// is negative, and an integer key of a map. A pair of braces in the place of an index, as in
/// `"$.cars[{}].cc"`, takes the index from `indices`, one for each pair in the order of the query, as a
/// replacement field of `std::format` takes its argument; with braces the query is no query of RFC 9535. A
/// count of indices that is not the count of pairs does not compile. After an error, `value` holds `T{}`.
/// After a success, the offset of the result is the place of the item. Bytes after the item are not read.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!detail::holds_a_view<T>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(const R &encoded, T &value, Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(), std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(R &encoded CBOR_CAPTURED_BY(value), T &value, Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(), std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(R encoded CBOR_CAPTURED_BY(value), T &value, Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(), std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

}

#endif
