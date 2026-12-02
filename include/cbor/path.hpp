// cbor::path_at: one value of a data item, named by a JSONPath query that selects one place (RFC 9535).
// This version reads the name segments and the index segments of a query; it refuses every other selector.
// https://www.rfc-editor.org/rfc/rfc9535
#ifndef CBOR_PATH_HPP
#define CBOR_PATH_HPP

#include "core.hpp"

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
};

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

struct no_report {
    static constexpr bool is_wanted = false;
    constexpr void operator()(errc, std::size_t) const noexcept {}
};

struct report_of_the_error {
    static constexpr bool is_wanted = true;
    decode_result found{0, errc{}};
    constexpr void operator()(errc ec, std::size_t offset) noexcept { found = {offset, ec}; }
};

template <byte B, class Report>
constexpr cursor<B> read_head_or_report(cursor<B> at, head &found, std::span<const B> encoded,
                                        Report &report) noexcept
{
    const std::size_t place = encoded.size() - at.remaining();
    cursor<B> next = read_head(std::move(at), found);
    if (!next) [[unlikely]] {
        if constexpr (Report::is_wanted) {
            const decode_result of_the_head = find_the_error_of_the_head(encoded.subspan(place));
            report(of_the_head.ec, of_the_head.offset + place);
        }
    }
    return next;
}

// Goes over whole data items with one count of the items that are still to come, so it needs no stack and
// no recursion, however deep the items are nested.
template <byte B, class Report>
constexpr cursor<B> skip_data_items(cursor<B> at, std::uint64_t pending, std::span<const B> encoded,
                                    Report &report) noexcept
{
    while (pending != 0) {
        head found{};
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
        --pending;
        if (found.major == major_type::byte_string || found.major == major_type::text_string) {
            at = split_at(std::move(at), found.argument).rest;
        } else if (found.major == major_type::array || found.major == major_type::map) {
            const std::uint64_t items_of_one = found.major == major_type::map ? 2 : 1;
            if (found.argument > at.remaining()) [[unlikely]]
                at = {};
            else
                pending += found.argument * items_of_one;
        } else if (found.major == major_type::tag) {
            ++pending;
        }
        if (!at || pending > at.remaining()) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
    }
    return at;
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

// Follows the segments from the root to the one item that they name, and gives the cursor at that item.
template <byte B, class Report>
constexpr cursor<B> follow(std::string_view text, std::span<const segment> segments, std::span<const B> encoded,
                           Report &report) noexcept
{
    cursor<B> at = start_at(encoded);
    for (const segment &step : segments) {
        const std::size_t place = encoded.size() - at.remaining();
        head container{};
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
                    is_found = !step.is_a_name && is_the_integer(key, step.index);
                } else {
                    std::uint64_t rest_of_the_key = 0;
                    if (key.major == major_type::byte_string)
                        at = split_at(std::move(at), key.argument).rest;
                    else if (key.major == major_type::array)
                        rest_of_the_key = key.argument;
                    else if (key.major == major_type::map)
                        rest_of_the_key = key.argument > at.remaining() ? at.remaining() + 1
                                                                        : key.argument + key.argument;
                    else if (key.major == major_type::tag)
                        rest_of_the_key = 1;
                    if (!at || rest_of_the_key > at.remaining()) [[unlikely]] {
                        report(errc::unexpected_end, encoded.size());
                        return {};
                    }
                    at = skip_data_items(std::move(at), rest_of_the_key, encoded, report);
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
            const bool counts_from_the_end = step.index < 0;
            const std::uint64_t distance = counts_from_the_end ? static_cast<std::uint64_t>(-step.index)
                                                               : static_cast<std::uint64_t>(step.index);
            const bool is_inside = counts_from_the_end ? distance <= container.argument : distance < container.argument;
            if (!is_inside) [[unlikely]] {
                report(errc::path_not_found, place);
                return {};
            }
            const std::uint64_t before = counts_from_the_end ? container.argument - distance : distance;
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
                                                                 std::span<const B> encoded)
{
    report_of_the_error report;
    const cursor<B> at = follow(text, segments, encoded, report);
    if (!at)
        return report.found;
    return find_the_error_inside<T>(encoded, encoded.size() - at.remaining());
}

template <byte B, data_item T>
constexpr decode_result read_at_the_path(std::string_view text, std::span<const segment> segments,
                                         std::span<const B> encoded, T &value)
{
    no_report report;
    cursor<B> at = follow(text, segments, encoded, report);
    const std::size_t place = encoded.size() - at.remaining();
    const cursor<B> end = at ? read(std::move(at), value) : cursor<B>{};
    if (!end) [[unlikely]] {
        value = T{};
        return find_the_error_at_the_path<B, T>(text, segments, encoded);
    }
    return {place, errc{}};
}

}

/// A JSONPath query as a template argument: `cbor::path_at<"$.cars[500].engine.cc">`. A query that this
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
    constexpr std::span<const detail::segment> steps() const noexcept
    {
        return std::span<const detail::segment>{segments}.first(count);
    }
};

/// Reads the one item that `path` names in the first data item of `encoded` into `value`. A name selects a
/// text key of a map, the first that matches. An index selects an element of an array, from the end when it
/// is negative, and an integer key of a map. After an error, `value` holds `T{}`. After a success, the offset
/// of the result is the place of the item. Bytes after the item are not read.
template <path_expression path, range_of_bytes R, detail::data_item T>
    requires(!detail::holds_a_view<T>)
constexpr decode_result path_at(const R &encoded, T &value)
{
    return detail::read_at_the_path(path.view(), path.steps(), detail::bytes_of(encoded), value);
}

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<R>)
constexpr decode_result path_at(R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::read_at_the_path(path.view(), path.steps(), detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr decode_result path_at(R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::read_at_the_path(path.view(), path.steps(), detail::bytes_of(encoded), value);
}

}

#endif
