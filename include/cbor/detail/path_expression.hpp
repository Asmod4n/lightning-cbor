// The query of a path as a template argument (JSONPath, RFC 9535, section 2).
// https://www.rfc-editor.org/rfc/rfc9535#section-2
#ifndef CBOR_DETAIL_PATH_EXPRESSION_HPP
#define CBOR_DETAIL_PATH_EXPRESSION_HPP

#include "concepts.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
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

constexpr fault_of_a_path parse_segments(std::string_view text, selectors_that_are_read selectors,
                                         std::span<segment> segments, std::size_t &count,
                                         std::string_view &rest) noexcept
{
    count = 0;
    rest = text;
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
            return fault_of_a_path::too_many_segments;
        const std::string_view at_the_segment = rest;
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
        if (selectors == selectors_that_are_read::name_and_index &&
            (found.is_a_slice || found.takes_an_argument)) {
            rest = at_the_segment;
            return fault_of_a_path::selector_is_not_read_yet;
        }
        ++count;
    }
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

} // namespace detail

/// A JSONPath query as a template argument: `cbor::structs::at_path<"$.cars[500].engine.cc">`. A query that
/// this version does not read does not compile.
template <std::size_t N> struct path_expression {
    std::array<char, N> text;
    std::array<detail::segment, N> segments{};
    std::size_t count = 0;
    consteval path_expression(const char (&literal)[N]) : text{std::to_array(literal)}
    {
        std::string_view rest;
        const detail::fault_of_a_path fault =
            detail::parse_segments(view(), detail::selectors_that_are_read::every_one, segments, count, rest);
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

} // namespace cbor

#endif
