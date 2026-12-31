// The query of a path as a template argument (JSONPath, RFC 9535, section 2).
// https://www.rfc-editor.org/rfc/rfc9535#section-2
#ifndef CBOR_DETAIL_PATH_EXPRESSION_HPP
#define CBOR_DETAIL_PATH_EXPRESSION_HPP

#include "characters_to_read.hpp"
#include "concepts.hpp"
#include "macros.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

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
    bool has_an_escape = false;
};

struct name_of_a_member {
    std::string_view characters;
    bool has_an_escape;
};

constexpr name_of_a_member name_in(std::string_view query, const segment &step) noexcept
{
    return {
        std::string_view{std::span<const char>{query}.subspan(step.start_of_the_name, step.size_of_the_name)},
        step.has_an_escape};
}

constexpr form_of_an_escape escape_of_a_query(char quote) noexcept
{
    return {.quote = quote, .has_a_slash = true, .has_a_number_in_braces = false};
}

template <class Predicate>
CBOR_COLD constexpr bool holds_for_each_part(std::string_view characters_with_escapes, Predicate predicate)
{
    characters_to_read text{characters_with_escapes};
    while (!text.is_at_the_end()) {
        if (!predicate(std::span<const char>{text.take_while([](char c) { return c != '\\'; })}))
            return false;
        if (text.is_at_the_end())
            return true;
        const char quote = text.remaining().starts_with("\\\"") ? '"' : '\'';
        const std::optional<char32_t> character = text.take_the_number_of_an_escape(escape_of_a_query(quote));
        if (!character || !predicate(octets_of(*character).used()))
            return false;
    }
    return true;
}

template <byte B>
constexpr bool is_the_name_with_escapes(std::span<const B> key, std::string_view characters) noexcept
{
    std::span<const B> rest = key;
    const bool each_part_is_in_the_key = holds_for_each_part(characters, [&rest](auto part) {
        if (rest.size() < part.size() ||
            !std::ranges::equal(rest.first(part.size()), part, {}, to_uint8<B>,
                                to_uint8<std::ranges::range_value_t<decltype(part)>>))
            return false;
        rest = rest.subspan(part.size());
        return true;
    });
    return each_part_is_in_the_key && rest.empty();
}

template <byte B> constexpr bool is_the_name(std::span<const B> key, name_of_a_member name) noexcept
{
    if (name.has_an_escape) [[unlikely]]
        return is_the_name_with_escapes(key, name.characters);
    if consteval {
        return std::ranges::equal(key, name.characters, {}, to_uint8<B>, to_uint8<char>);
    } else {
        return std::string_view{view_as<char>(key)} == name.characters;
    }
}

constexpr std::optional<std::uint8_t> octet_of_the_name(std::string_view characters_with_escapes,
                                                        std::size_t place) noexcept
{
    std::optional<std::uint8_t> octet;
    std::size_t octets_before = place;
    holds_for_each_part(characters_with_escapes, [&octet, &octets_before](auto part) {
        if (octets_before < part.size()) {
            octet = to_uint8(part.subspan(octets_before).front());
            return false;
        }
        octets_before -= part.size();
        return true;
    });
    return octet;
}

constexpr bool is_the_same_name(name_of_a_member a, name_of_a_member b) noexcept
{
    if (!a.has_an_escape)
        return is_the_name(std::span<const char>{a.characters}, b);
    if (!b.has_an_escape)
        return is_the_name(std::span<const char>{b.characters}, a);
    for (std::size_t place = 0;; ++place) {
        const std::optional<std::uint8_t> octet = octet_of_the_name(a.characters, place);
        if (octet != octet_of_the_name(b.characters, place))
            return false;
        if (!octet)
            return true;
    }
}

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

template <index_argument... Indices>
constexpr std::array<path_argument, sizeof...(Indices)> path_arguments_of(Indices... indices) noexcept
{
    return {as_a_path_argument(indices)...};
}

enum class fault_of_a_path : std::uint8_t {
    none,
    no_root_identifier,
    not_a_segment,
    empty_member_name,
    not_an_escape,
    string_has_no_end,
    not_an_integer_of_a_query,
    selector_is_not_read_yet,
    slice_with_a_negative_step_is_not_read_yet,
    bracket_has_no_end,
    braces_are_not_empty,
    too_many_segments,
};

[[noreturn]] inline void the_path_is_not_valid(fault_of_a_path) noexcept
{
    std::terminate();
}

enum class selectors_that_are_read : std::uint8_t { every_one, name_and_index };

constexpr bool is_a_blank(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}
constexpr bool is_a_name_first(char c) noexcept
{
    const char first_byte_outside_ascii = '\x80';
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
           static_cast<unsigned char>(c) >= static_cast<unsigned char>(first_byte_outside_ascii);
}

inline constexpr std::int64_t greatest_integer_of_a_query = 9007199254740991;

class reader_of_a_query
{
  public:
    constexpr reader_of_a_query(std::string_view query, selectors_that_are_read which) noexcept
        : text{query}, size_of_the_query{query.size()}, selectors{which}
    {
    }
    constexpr std::size_t offset() const noexcept { return size_of_the_query - text.remaining().size(); }
    constexpr std::size_t count_of_segments() const noexcept { return count; }

    constexpr fault_of_a_path read(std::span<segment> segments) noexcept
    {
        if (!text.takes('$'))
            return fault_of_a_path::no_root_identifier;
        for (;; ++count) {
            skip_the_blanks();
            if (text.is_at_the_end())
                return fault_of_a_path::none;
            if (count == segments.size())
                return fault_of_a_path::too_many_segments;
            const characters_to_read at_the_segment = text;
            segment &found = segments.subspan(count).front();
            const fault_of_a_path fault = read_a_segment(found);
            if (fault != fault_of_a_path::none)
                return fault;
            if (selectors == selectors_that_are_read::name_and_index &&
                (found.is_a_slice || found.takes_an_argument)) {
                text = at_the_segment;
                return fault_of_a_path::selector_is_not_read_yet;
            }
        }
    }

  private:
    constexpr void skip_the_blanks() noexcept { text.take_while(is_a_blank); }

    constexpr fault_of_a_path read_a_segment(segment &found) noexcept
    {
        found = {false, 0, 0, 0};
        if (text.takes('.'))
            return read_behind_the_point(found);
        if (!text.takes('['))
            return fault_of_a_path::not_a_segment;
        skip_the_blanks();
        if (text.is_at_the_end())
            return fault_of_a_path::bracket_has_no_end;
        const fault_of_a_path fault = read_a_selector(found);
        if (fault != fault_of_a_path::none)
            return fault;
        skip_the_blanks();
        if (text.is_at_the_end())
            return fault_of_a_path::bracket_has_no_end;
        return text.takes(']') ? fault_of_a_path::none : fault_of_a_path::selector_is_not_read_yet;
    }

    constexpr fault_of_a_path read_behind_the_point(segment &found) noexcept
    {
        if (text.is_at('.'))
            return fault_of_a_path::selector_is_not_read_yet;
        found.is_a_slice = text.takes('*');
        if (found.is_a_slice)
            return fault_of_a_path::none;
        found.is_a_name = true;
        found.start_of_the_name = offset();
        const std::string_view name =
            text.take_while([](char c) { return is_a_name_first(c) || is_a_decimal_digit(c); });
        found.size_of_the_name = name.size();
        return name.empty() || is_a_decimal_digit(name.front()) ? fault_of_a_path::empty_member_name
                                                                : fault_of_a_path::none;
    }

    constexpr fault_of_a_path read_a_selector(segment &found) noexcept
    {
        if (text.is_at('\'') || text.is_at('"'))
            return read_a_quoted_name(found);
        found.takes_an_argument = text.takes('{');
        if (found.takes_an_argument)
            return text.takes('}') ? fault_of_a_path::none : fault_of_a_path::braces_are_not_empty;
        found.is_a_slice = text.takes('*');
        return found.is_a_slice ? fault_of_a_path::none : read_an_index_or_a_slice(found);
    }

    constexpr fault_of_a_path read_a_quoted_name(segment &found) noexcept
    {
        const char quote = text.take(1).front();
        found.is_a_name = true;
        found.start_of_the_name = offset();
        for (;;) {
            text.take_while(
                [quote](char c) { return c != quote && c != '\\' && !is_a_control_character(c); });
            if (!text.is_at('\\'))
                break;
            characters_to_read behind_the_escape = text;
            const std::optional<char32_t> character =
                behind_the_escape.take_the_number_of_an_escape(escape_of_a_query(quote));
            if (!character || !is_a_unicode_scalar_value(*character))
                return fault_of_a_path::not_an_escape;
            text = behind_the_escape;
            found.has_an_escape = true;
        }
        found.size_of_the_name = offset() - found.start_of_the_name;
        return text.takes(quote) ? fault_of_a_path::none : fault_of_a_path::string_has_no_end;
    }

    constexpr fault_of_a_path read_an_index_or_a_slice(segment &found) noexcept
    {
        const bool has_a_first_integer = an_integer_starts();
        if (has_a_first_integer && !reads_an_integer(found.index))
            return fault_of_a_path::not_an_integer_of_a_query;
        skip_the_blanks();
        found.is_a_slice = text.takes(':');
        if (!found.is_a_slice)
            return has_a_first_integer ? fault_of_a_path::none : fault_of_a_path::selector_is_not_read_yet;
        skip_the_blanks();
        found.has_an_end = an_integer_starts();
        if (found.has_an_end && !reads_an_integer(found.end))
            return fault_of_a_path::not_an_integer_of_a_query;
        skip_the_blanks();
        if (text.takes(':')) {
            skip_the_blanks();
            if (an_integer_starts() && !reads_an_integer(found.step))
                return fault_of_a_path::not_an_integer_of_a_query;
        }
        return found.step < 0 ? fault_of_a_path::slice_with_a_negative_step_is_not_read_yet
                              : fault_of_a_path::none;
    }

    constexpr bool an_integer_starts() const noexcept
    {
        return !text.is_at_the_end() && (text.is_at('-') || is_a_decimal_digit(text.remaining().front()));
    }

    constexpr bool reads_an_integer(std::int64_t &integer) noexcept
    {
        const bool is_negative = text.takes('-');
        const std::optional<std::int64_t> magnitude =
            text.take_the_number_without_leading_zeros<std::int64_t>();
        if (!magnitude || *magnitude > greatest_integer_of_a_query || (is_negative && *magnitude == 0))
            return false;
        integer = is_negative ? -*magnitude : *magnitude;
        return true;
    }

    characters_to_read text;
    std::size_t size_of_the_query;
    selectors_that_are_read selectors;
    std::size_t count = 0;
};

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

constexpr std::uint64_t bound_of_a_slice(std::int64_t bound, std::uint64_t count) noexcept
{
    if (bound >= 0)
        return std::min(static_cast<std::uint64_t>(bound), count);
    const std::uint64_t distance = std::uint64_t{0} - static_cast<std::uint64_t>(bound);
    return distance <= count ? count - distance : 0;
}

struct bounds_of_a_slice {
    std::uint64_t lower;
    std::uint64_t upper;
    std::uint64_t step;
    constexpr bool selects_nothing() const noexcept { return step == 0 || lower >= upper; }
};

constexpr bounds_of_a_slice bounds_in_an_array(const segment &slice, std::uint64_t count) noexcept
{
    return {bound_of_a_slice(slice.index, count),
            slice.has_an_end ? bound_of_a_slice(slice.end, count) : count,
            static_cast<std::uint64_t>(slice.step)};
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

} // namespace detail

/// A JSONPath query as a template argument: `cbor::structs::at_path<"$.cars[500].engine.cc">`. A query that
/// this version does not read does not compile.
template <std::size_t N> struct path_expression {
    std::array<char, N> text;
    std::array<detail::segment, N> segments{};
    std::size_t count = 0;
    consteval path_expression(const char (&literal)[N]) : text{std::to_array(literal)}
    {
        detail::reader_of_a_query reader{view(), detail::selectors_that_are_read::every_one};
        const detail::fault_of_a_path fault = reader.read(segments);
        count = reader.count_of_segments();
        if (fault != detail::fault_of_a_path::none)
            detail::the_path_is_not_valid(fault);
    }
    constexpr std::string_view view() const & noexcept
    {
        return std::string_view{std::span{text}.template first<N - 1>()};
    }
    void view() const && = delete;
    /// The count of indices that a call gives: one for each pair of braces in the query.
    constexpr std::size_t count_of_arguments() const noexcept
    {
        return detail::count_of_arguments_of(steps());
    }
    /// The count of arguments that the segments before segment `k` take.
    constexpr std::size_t count_of_arguments_before(std::size_t k) const noexcept
    {
        return detail::count_of_arguments_of(steps().first(k));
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
template <auto path, class... Indices>
concept names_one_item_with =
    !path.selects_several_items() && sizeof...(Indices) == path.count_of_arguments();
template <auto path, class... Indices>
concept selects_items_with = path.selects_several_items() && sizeof...(Indices) == path.count_of_arguments();
} // namespace detail

} // namespace cbor

#endif
