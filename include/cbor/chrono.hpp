// The times, the dates, the durations and the periods as data items and as text (RFC 8949, sections 3.4.1 and
// 3.4.2; RFC 8943; RFC 9581; RFC 3339). A program that reads or writes one includes this file; the other
// files do without <chrono>. https://www.rfc-editor.org/rfc/rfc9581
#ifndef CBOR_CHRONO_HPP
#define CBOR_CHRONO_HPP

#include "detail/times.hpp"

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace cbor
{

/// A date and a time as a text names them. `local` is what the clock of the text shows, exact to the
/// nanosecond, so `t.local - std::chrono::floor<std::chrono::days>(t.local)` is the time of the day. `offset`
/// is the difference from UTC that the text names, such as 60 minutes for `+01:00` and 0 for `Z`; it is empty
/// where the text names none. It is no data item.
struct date_time {
    std::chrono::local_time<std::chrono::nanoseconds> local{};
    std::optional<std::chrono::minutes> offset;
    /// The time in UTC. It is empty where `offset` is empty, because then nothing says which time it is,
    /// where `offset` is a day or longer, and where the time does not fit into nanoseconds of 64 bits.
    constexpr std::optional<std::chrono::sys_time<std::chrono::nanoseconds>> get_sys_time() const noexcept
    {
        using std::chrono::nanoseconds;
        constexpr std::chrono::minutes one_day = std::chrono::days{1};
        const nanoseconds shown = local.time_since_epoch();
        if (!offset || *offset <= -one_day || *offset >= one_day) [[unlikely]]
            return std::nullopt;
        const nanoseconds difference{*offset};
        if (difference < nanoseconds::zero() ? shown > nanoseconds::max() + difference
                                             : shown < nanoseconds::min() + difference) [[unlikely]]
            return std::nullopt;
        return std::chrono::sys_time<nanoseconds>{shown - difference};
    }
    constexpr bool operator==(const date_time &) const noexcept = default;
};

/// The type that `cbor::period` and `cbor::local_period` name: a specific interval of time (RFC 9581,
/// section 5). A period whose `end` is not later than its `start` contains no time.
template <class TimePoint> struct basic_period {
    TimePoint start{};
    TimePoint end{};
    /// Says whether `time` is in the period. `start` is in it and `end` is not, so two periods where one ends
    /// as the other starts have no time in common.
    constexpr bool contains(const TimePoint &time) const noexcept { return start <= time && time < end; }
    constexpr bool operator==(const basic_period &) const noexcept = default;
};

/// A period in UTC. In a message it is tag 1003 with the start and the end. A read also takes a start or an
/// end with a duration. `cbor::schema` does not take it.
using period = basic_period<std::chrono::sys_time<std::chrono::nanoseconds>>;

/// A period on a clock whose offset from UTC nobody names, such as the clock of a log. It is no data item.
using local_period = basic_period<std::chrono::local_time<std::chrono::nanoseconds>>;

namespace detail
{

inline constexpr std::uint64_t tag_of_a_period = 1003;
template <> inline constexpr std::array<std::uint64_t, 1> tags_of_its_own<period>{tag_of_a_period};

constexpr bool the_sum_is_in_range(std::chrono::nanoseconds a, std::chrono::nanoseconds b) noexcept
{
    return b < std::chrono::nanoseconds::zero() ? a >= std::chrono::nanoseconds::min() - b
                                                : a <= std::chrono::nanoseconds::max() - b;
}

struct elements_of_a_period {
    std::optional<std::chrono::nanoseconds> start;
    std::optional<std::chrono::nanoseconds> end;
    std::optional<std::chrono::nanoseconds> duration;
};

template <class TimePoint>
constexpr errc the_elements_give_the_period(const elements_of_a_period &elements,
                                            basic_period<TimePoint> &value) noexcept
{
    const std::chrono::nanoseconds zero{0};
    const std::chrono::nanoseconds duration = elements.duration.value_or(zero);
    if (duration == std::chrono::nanoseconds::min() ||
        (elements.start && !the_sum_is_in_range(*elements.start, duration)) ||
        (elements.end && !the_sum_is_in_range(*elements.end, -duration))) [[unlikely]]
        return errc::result_out_of_range;
    const std::chrono::nanoseconds start =
        elements.start ? *elements.start : elements.end.value_or(zero) - duration;
    const std::chrono::nanoseconds end = elements.end ? *elements.end : start + duration;
    value = {TimePoint{start}, TimePoint{end}};
    return errc{};
}

template <byte B, class Report>
constexpr cursor<B> read_the_element_of_a_period(cursor<B> at, std::optional<std::chrono::nanoseconds> &value,
                                                 std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t place_of_the_map = place_in(encoded, at);
    parts_of_an_extended_time parts{};
    at = read_the_map_of_an_extended_time(std::move(at), parts, encoded, report);
    if (!at) [[unlikely]]
        return {};
    std::chrono::nanoseconds found{};
    if (!the_parts_give_the_duration(parts, found)) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_map);
        return {};
    }
    value = found;
    return at;
}

template <byte B, class Report>
constexpr cursor<B> read_or_report(cursor<B> at, period &value, std::span<const B> encoded,
                                   Report &report) noexcept
{
    constexpr std::uint64_t start_and_end = 2;
    constexpr std::uint64_t with_a_duration = 3;
    const std::size_t place_of_the_tag = place_in(encoded, at);
    head found{};
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (!takes<period>(found)) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_tag);
        return {};
    }
    const std::size_t place_of_the_array = place_in(encoded, at);
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    const bool has_a_duration = found.argument == with_a_duration;
    if (found.major != major_type::array || (found.argument != start_and_end && !has_a_duration))
        [[unlikely]] {
        report(errc::incorrect_type, place_of_the_array);
        return {};
    }
    elements_of_a_period elements;
    for (std::optional<std::chrono::nanoseconds> *element : {&elements.start, &elements.end}) {
        if (has_a_duration && at.starts_with(initial_byte_of_null))
            at = split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
        else
            at = read_the_element_of_a_period(std::move(at), *element, encoded, report);
        if (!at) [[unlikely]]
            return {};
    }
    if (has_a_duration) {
        if (elements.start.has_value() == elements.end.has_value()) [[unlikely]] {
            report(errc::incorrect_type, place_of_the_array);
            return {};
        }
        at = read_the_element_of_a_period(std::move(at), elements.duration, encoded, report);
        if (!at) [[unlikely]]
            return {};
    }
    const errc error = the_elements_give_the_period(elements, value);
    if (error != errc{}) [[unlikely]] {
        report(error, place_of_the_array);
        return {};
    }
    return at;
}

template <class S> constexpr void append(S &sink, const period &value)
{
    constexpr std::uint64_t start_and_end = 2;
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_a_period));
    sink.put_head(head_in_shortest_form(major_type::array, start_and_end));
    append_the_map_of_an_extended_time(sink, value.start.time_since_epoch());
    append_the_map_of_an_extended_time(sink, value.end.time_since_epoch());
}

constexpr errc take_the_date_time_of_a_log(characters_to_read &text, date_time &value) noexcept
{
    const std::optional<date_time_in_a_text> found = take_the_date_time(text, date_time_of_a_log);
    if (!found) [[unlikely]]
        return errc::invalid_argument;
    std::uint64_t units = 0;
    std::chrono::nanoseconds shown{};
    if (!the_digits_give_the_units(found->digits_of_the_fraction,
                                   units_of_a_second_of<std::chrono::nanoseconds>, units) ||
        !the_seconds_and_the_fraction_give_the_duration(
            {found->as_the_clock_shows_it.time_since_epoch().count(), static_cast<std::int64_t>(units)},
            shown)) [[unlikely]]
        return errc::result_out_of_range;
    value = {std::chrono::local_time<std::chrono::nanoseconds>{shown}, found->offset};
    return errc{};
}

template <class TimePoint>
constexpr errc take_the_side_of_a_period(characters_to_read &text,
                                         std::optional<std::chrono::nanoseconds> &time,
                                         std::optional<std::chrono::nanoseconds> &duration) noexcept
{
    if (text.is_at('P')) {
        const std::optional<std::chrono::seconds> found = take_the_duration(text);
        if (!found || duration) [[unlikely]]
            return errc::invalid_argument;
        if (*found >= longer_than_each_duration) [[unlikely]]
            return errc::result_out_of_range;
        duration = *found;
        return errc{};
    }
    date_time found;
    const errc error = take_the_date_time_of_a_log(text, found);
    if (error != errc{}) [[unlikely]]
        return error;
    const bool is_in_utc = std::same_as<TimePoint, decltype(period::start)>;
    if (found.offset.has_value() != is_in_utc) [[unlikely]]
        return errc::invalid_argument;
    if (!is_in_utc) {
        time = found.local.time_since_epoch();
        return errc{};
    }
    const auto in_utc = found.get_sys_time();
    if (!in_utc) [[unlikely]]
        return errc::result_out_of_range;
    time = in_utc->time_since_epoch();
    return errc{};
}

template <class TimePoint>
constexpr errc take_the_period(characters_to_read &text, basic_period<TimePoint> &value) noexcept
{
    elements_of_a_period elements;
    const errc of_the_start = take_the_side_of_a_period<TimePoint>(text, elements.start, elements.duration);
    if (of_the_start != errc{}) [[unlikely]]
        return of_the_start;
    if (!text.takes('/')) [[unlikely]]
        return errc::invalid_argument;
    const errc of_the_end = take_the_side_of_a_period<TimePoint>(text, elements.end, elements.duration);
    if (of_the_end != errc{}) [[unlikely]]
        return of_the_end;
    if (elements.start && elements.end && *elements.end < *elements.start) [[unlikely]]
        return errc::invalid_argument;
    return the_elements_give_the_period(elements, value);
}

} // namespace detail

/// Reads the date and the time at the start of `text` into `value`, as `std::from_chars` reads a number.
/// After a success, `offset` is the count of characters that they took. The form is the one of RFC 3339, such
/// as `2026-12-17T05:00:00.5+01:00`, and what appendix A of it adds from ISO 8601: a comma in front of the
/// fraction, no seconds, no offset, and an offset with no colon or no minutes, such as `+0100` and `+01`. One
/// blank can stand in the place of the `T`. So in `2026-12-17 05:00:00,200` the 200 is the fraction, and not
/// the next column of a table. A letter, a digit or an underscore directly behind the time is an error, and
/// so are a day that the calendar does not have, the hour 24, a fraction of a minute, as in `05:00.5`, and
/// the second 60 where the offset says that no second leaps then. The second 60 is read as the start of the
/// next minute. After an error, `offset` is zero, `value` is `date_time{}`, and `ec` is
/// `errc::result_out_of_range` for a time that nanoseconds of 64 bits do not hold, which are the times from
/// September 1677 to April 2262, and for a fraction finer than a nanosecond, and `errc::invalid_argument` for
/// each other text.
constexpr const decode_result from_chars(std::string_view text, date_time &value) noexcept
{
    detail::characters_to_read rest{text};
    value = {};
    const errc error = detail::take_the_date_time_of_a_log(rest, value);
    if (error != errc{}) [[unlikely]]
        return {0, error};
    return {text.size() - rest.remaining().size(), errc{}};
}

/// Reads the period at the start of `text` into `value`: a start, a slash and an end, such as
/// `2026-12-17T05:00:00Z/2026-12-17T05:15:00Z` (RFC 3339, appendix A). Each of the two is written as the
/// `from_chars` of a `date_time` reads it, and one of the two can be a duration, such as `PT15M`, `PT1H30M`
/// or `P7D`. A month and a year have no fixed length, so a duration that names one is an error. For a
/// `cbor::period` each time names its offset from UTC, and for a `cbor::local_period` none does. An end
/// before the start is an error. After an error, `offset` is zero, `value` is empty, and `ec` is
/// `errc::result_out_of_range` for a time that does not fit and `errc::invalid_argument` for each other text.
template <class TimePoint>
constexpr const decode_result from_chars(std::string_view text, basic_period<TimePoint> &value) noexcept
{
    detail::characters_to_read rest{text};
    value = {};
    const errc error = detail::take_the_period(rest, value);
    if (error != errc{}) [[unlikely]]
        return {0, error};
    return {text.size() - rest.remaining().size(), errc{}};
}

} // namespace cbor

#endif
