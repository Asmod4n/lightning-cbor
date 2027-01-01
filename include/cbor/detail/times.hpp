// The times and the durations (RFC 8949, section 3.4.2; RFC 8943; RFC 9581).
// https://www.rfc-editor.org/rfc/rfc9581
#ifndef CBOR_DETAIL_TIMES_HPP
#define CBOR_DETAIL_TIMES_HPP

#include "floating_point.hpp"
#include "skip.hpp"
#include "time_tags.hpp"
#include "time_text.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace cbor::detail
{

inline constexpr std::int64_t least_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::min() / std::chrono::January / 1}.time_since_epoch().count();
inline constexpr std::int64_t greatest_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::max() / std::chrono::December / 31}.time_since_epoch().count();
static_assert(std::in_range<std::int32_t>(least_days_of_a_date) &&
              std::in_range<std::int32_t>(greatest_days_of_a_date));
static_assert(std::in_range<std::chrono::days::rep>(least_days_of_a_date) &&
              std::in_range<std::chrono::days::rep>(greatest_days_of_a_date));

constexpr bool the_days_give_a_date(std::int64_t days) noexcept
{
    return days >= least_days_of_a_date && days <= greatest_days_of_a_date;
}

constexpr std::int32_t saturating_days(std::int64_t days) noexcept
{
    return static_cast<std::int32_t>(std::clamp(days, least_days_of_a_date, greatest_days_of_a_date));
}

static_assert(std::numeric_limits<std::chrono::sys_seconds::rep>::digits >=
              std::numeric_limits<std::int64_t>::digits);
static_assert(std::numeric_limits<std::chrono::nanoseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits &&
              std::numeric_limits<std::chrono::microseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits &&
              std::numeric_limits<std::chrono::milliseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits);

struct time_that_is_no_data_item {
    static constexpr kind_of_a_time kind = kind_of_a_time::no_time;
    static constexpr bool misses_its_header = false;
};
template <class Rep, class Period>
struct time_on_the_wire<std::chrono::duration<Rep, Period>> : time_that_is_no_data_item {};
template <class Clock, class D>
struct time_on_the_wire<std::chrono::time_point<Clock, D>> : time_that_is_no_data_item {};
template <> struct time_on_the_wire<std::chrono::year_month_day_last> : time_that_is_no_data_item {};

struct duration_that_is_a_data_item {
    static constexpr kind_of_a_time kind = kind_of_a_time::duration;
    static constexpr bool misses_its_header = false;
};
template <> struct time_on_the_wire<std::chrono::seconds> : duration_that_is_a_data_item {};
template <> struct time_on_the_wire<std::chrono::milliseconds> : duration_that_is_a_data_item {};
template <> struct time_on_the_wire<std::chrono::microseconds> : duration_that_is_a_data_item {};
template <> struct time_on_the_wire<std::chrono::nanoseconds> : duration_that_is_a_data_item {};

template <duration_of_rfc9581 D> struct time_on_the_wire<std::chrono::sys_time<D>> {
    static constexpr kind_of_a_time kind = kind_of_a_time::extended_time;
    static constexpr bool misses_its_header = false;
};

template <> struct time_on_the_wire<std::chrono::sys_seconds> {
    static constexpr kind_of_a_time kind = kind_of_a_time::epoch_based_time;
    static constexpr bool misses_its_header = false;
    using content = std::int64_t;
    static constexpr content content_of(const std::chrono::sys_seconds &value) noexcept
    {
        return value.time_since_epoch().count();
    }
    static constexpr std::chrono::sys_seconds time_of(content seconds) noexcept
    {
        return std::chrono::sys_seconds{std::chrono::seconds{seconds}};
    }
};

template <> struct time_on_the_wire<std::chrono::year_month_day> {
    static constexpr kind_of_a_time kind = kind_of_a_time::date;
    static constexpr bool misses_its_header = false;
    using content = std::int32_t;
    static constexpr content content_of(const std::chrono::year_month_day &value) noexcept
    {
        return saturating_days(std::chrono::sys_days{value}.time_since_epoch().count());
    }
    static constexpr std::chrono::year_month_day time_of(content days) noexcept
    {
        return std::chrono::sys_days{std::chrono::days{saturating_days(days)}};
    }
    static constexpr bool gives_a_date(content days) noexcept { return the_days_give_a_date(days); }
};

constexpr bool the_float_is_in_the_range_of_the_seconds(double wide) noexcept
{
    constexpr double two_to_the_63 = -static_cast<double>(std::numeric_limits<std::int64_t>::min());
    return wide >= -two_to_the_63 && wide < two_to_the_63;
}

constexpr bool the_float_gives_whole_seconds(double wide, std::int64_t &seconds) noexcept
{
    if (!the_float_is_in_the_range_of_the_seconds(wide)) [[unlikely]]
        return false;
    seconds = static_cast<std::int64_t>(wide);
    return static_cast<double>(seconds) == wide;
}

constexpr bool the_head_gives_whole_seconds(const head &found, std::int64_t &seconds) noexcept
{
    if (is_a_floating_point_number(found))
        return the_float_gives_whole_seconds(std::bit_cast<double>(bits_of_double_precision(found)), seconds);
    return the_head_gives_the_signed_integer(found, seconds);
}

inline constexpr std::uint64_t key_of_the_critical_timescale = 13;
inline constexpr std::uint64_t argument_of_the_key_of_the_timescale = 0;
inline constexpr std::uint64_t argument_of_the_second_key_of_the_timescale = 12;
inline constexpr std::uint64_t timescale_of_utc = 0;
inline constexpr unsigned digits_of_a_step_of_the_fraction_keys = 3;
inline constexpr unsigned digits_of_the_finest_fraction_key = 18;
inline constexpr std::uint64_t least_bytes_of_a_pair = 2;

template <duration_of_rfc9581 D> constexpr seconds_and_fraction seconds_and_fraction_of(D since) noexcept
{
    constexpr std::chrono::seconds one_second{1};
    D fraction = since % one_second;
    if (fraction < D::zero())
        fraction += one_second;
    return {std::chrono::floor<std::chrono::seconds>(since).count(), fraction.count()};
}

template <duration_of_rfc9581 D>
constexpr D duration_of_seconds_and_fraction_in_range(seconds_and_fraction parts) noexcept
{
    constexpr std::chrono::seconds one_second{1};
    const D fraction{static_cast<typename D::rep>(parts.fraction)};
    return parts.seconds >= 0 ? D{std::chrono::seconds{parts.seconds}} + fraction
                              : D{std::chrono::seconds{parts.seconds + 1}} + (fraction - D{one_second});
}

template <duration_of_rfc9581 D>
constexpr bool the_seconds_and_the_fraction_give_the_duration(seconds_and_fraction parts, D &value) noexcept
{
    if (parts < least_seconds_and_fraction_of<D> || parts > greatest_seconds_and_fraction_of<D>) [[unlikely]]
        return false;
    value = duration_of_seconds_and_fraction_in_range<D>(parts);
    return true;
}

struct parts_of_an_extended_time {
    std::int64_t seconds = 0;
    std::uint64_t fraction = 0;
    unsigned digits_of_the_fraction = 0;
};

template <source_of_heads S, class Report>
constexpr S read_the_map_of_an_extended_time(S at, parts_of_an_extended_time &parts,
                                             typename S::whole encoded,
                                             Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    const std::size_t place_of_the_map = place_in(encoded, at);
    head map{};
    at = read_head_or_report(std::move(at), map, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (map.major != major_type::map) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    if (the_count_is_more_than_the_rest_holds(map.argument, least_bytes_of_a_pair, at)) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    bool has_a_base_time = false;
    bool the_base_time_is_a_float = false;
    bool has_a_timescale = false;
    for (std::uint64_t pair = 0; pair < map.argument; ++pair) {
        const std::size_t place_of_the_key = place_in(encoded, at);
        const S at_the_key = at;
        head key{};
        at = read_head_or_report(std::move(at), key, encoded, report);
        if (!at) [[unlikely]]
            return {};
        const bool is_a_fraction = key.major == major_type::negative_integer &&
                                   key.argument < digits_of_the_finest_fraction_key &&
                                   (key.argument + 1) % digits_of_a_step_of_the_fraction_keys == 0;
        const bool is_a_timescale =
            (key.major == major_type::unsigned_integer && key.argument == key_of_the_critical_timescale) ||
            (key.major == major_type::negative_integer &&
             (key.argument == argument_of_the_key_of_the_timescale ||
              key.argument == argument_of_the_second_key_of_the_timescale));
        const bool is_the_base_time =
            key.major == major_type::unsigned_integer && key.argument == key_of_the_base_time;
        if (!is_the_base_time && !is_a_fraction && !is_a_timescale) {
            if (key.major != major_type::negative_integer && key.major != major_type::text_string)
                [[unlikely]] {
                report(errc::incorrect_type, place_of_the_key);
                return {};
            }
            at = skip_data_items(at_the_key, 2, encoded, report);
            if (!at) [[unlikely]]
                return {};
            continue;
        }
        const bool is_new = is_the_base_time ? !has_a_base_time
                            : is_a_fraction  ? parts.digits_of_the_fraction == 0
                                             : !has_a_timescale;
        if (!the_key_is_new_or_report(is_new, place_of_the_key, report)) [[unlikely]]
            return {};
        const std::size_t place_of_the_value = place_in(encoded, at);
        head value{};
        at = read_head_or_report(std::move(at), value, encoded, report);
        if (!at) [[unlikely]]
            return {};
        if (is_the_base_time) [[likely]] {
            has_a_base_time = true;
            the_base_time_is_a_float = is_a_floating_point_number(value);
            if (!the_head_gives_whole_seconds(value, parts.seconds)) [[unlikely]] {
                report(the_base_time_is_a_float || takes<std::int64_t>(value) ? errc::result_out_of_range
                                                                              : errc::incorrect_type,
                       place_of_the_value);
                return {};
            }
        } else if (is_a_fraction) {
            if (value.major != major_type::unsigned_integer) [[unlikely]] {
                report(errc::incorrect_type, place_of_the_value);
                return {};
            }
            parts.fraction = value.argument;
            parts.digits_of_the_fraction = static_cast<unsigned>(key.argument) + 1;
        } else {
            has_a_timescale = true;
            if (value.major != major_type::unsigned_integer || value.argument != timescale_of_utc)
                [[unlikely]] {
                report(value.major == major_type::unsigned_integer ? errc::result_out_of_range
                                                                   : errc::incorrect_type,
                       place_of_the_value);
                return {};
            }
        }
    }
    if (!has_a_base_time) [[unlikely]] {
        report(errc::key_not_found, place_of_the_map);
        return {};
    }
    if (the_base_time_is_a_float && parts.digits_of_the_fraction != 0) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    return at;
}

template <duration_of_rfc9581 D>
constexpr bool the_parts_give_the_duration(const parts_of_an_extended_time &parts, D &value) noexcept
{
    constexpr std::uint64_t units_of_a_second = units_of_a_second_of<D>;
    constexpr auto digits_of_the_type = static_cast<unsigned>(argument_of_the_key_of_the_fraction_of<D> + 1);
    std::uint64_t carried_seconds = parts.fraction / units_of_a_second;
    std::uint64_t units = parts.fraction % units_of_a_second;
    if (parts.digits_of_the_fraction != digits_of_the_type) {
        const std::uint64_t units_of_the_key = ten_to_the(parts.digits_of_the_fraction);
        const std::uint64_t rest = parts.fraction % units_of_the_key;
        carried_seconds = parts.fraction / units_of_the_key;
        if (units_of_the_key >= units_of_a_second) {
            const std::uint64_t finer_by = units_of_the_key / units_of_a_second;
            if (rest % finer_by != 0) [[unlikely]]
                return false;
            units = rest / finer_by;
        } else {
            units = rest * (units_of_a_second / units_of_the_key);
        }
    }
    if (carried_seconds > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        parts.seconds > std::numeric_limits<std::int64_t>::max() - static_cast<std::int64_t>(carried_seconds))
        [[unlikely]]
        return false;
    const std::int64_t seconds = parts.seconds + static_cast<std::int64_t>(carried_seconds);
    return the_seconds_and_the_fraction_give_the_duration({seconds, static_cast<std::int64_t>(units)}, value);
}

constexpr double half_a_unit_in_the_last_place(const head &found) noexcept
{
    const binary_format format = found.information == rfc8949::information_of_half_precision     ? binary16
                                 : found.information == rfc8949::information_of_single_precision ? binary32
                                                                                                 : binary64;
    const std::uint64_t least_exponent = binary64.bias() - format.bias() + 1;
    const std::uint64_t exponent = std::max(
        (bits_of_double_precision(found) >> binary64.bits_of_significand) & binary64.greatest_exponent(),
        least_exponent);
    const std::uint64_t below_the_exponent = std::uint64_t{format.bits_of_significand} + 1;
    if (exponent <= below_the_exponent)
        return 0;
    return std::bit_cast<double>((exponent - below_the_exponent) << binary64.bits_of_significand);
}

template <duration_of_rfc9581 D>
constexpr bool the_float_gives_the_nearest_duration(const head &found, D &value) noexcept
{
    constexpr double half = 0.5;
    constexpr double halves_of_a_float_beside_the_nearest_one = 3;
    constexpr auto units_of_a_second = static_cast<double>(units_of_a_second_of<D>);
    const auto number = std::bit_cast<double>(bits_of_double_precision(found));
    std::int64_t seconds = 0;
    if (the_float_gives_whole_seconds(number, seconds))
        return the_seconds_and_the_fraction_give_the_duration({seconds, 0}, value);
    if (!the_float_is_in_the_range_of_the_seconds(number)) [[unlikely]]
        return false;
    double fraction = number - static_cast<double>(seconds);
    if (fraction < 0) {
        --seconds;
        fraction += 1;
    }
    const auto units = static_cast<std::int64_t>(fraction * units_of_a_second + half);
    const double rounded_by = static_cast<double>(units) / units_of_a_second - fraction;
    const double what_the_float_cannot_tell =
        halves_of_a_float_beside_the_nearest_one * half_a_unit_in_the_last_place(found) +
        std::numeric_limits<double>::epsilon();
    if (rounded_by > what_the_float_cannot_tell || -rounded_by > what_the_float_cannot_tell) [[unlikely]]
        return false;
    const bool is_the_next_second = units > greatest_fraction_of_a_second_of<D>;
    return the_seconds_and_the_fraction_give_the_duration(
        {seconds + (is_the_next_second ? 1 : 0), is_the_next_second ? 0 : units}, value);
}

template <byte B, class F> constexpr auto with_the_characters_of(std::span<const B> bytes, F function)
{
    if consteval {
        std::string characters(bytes.size(), '\0');
        copy_as(bytes, std::span<char>{characters});
        return function(std::string_view{characters});
    } else {
        const std::span<const char> characters = view_as<char>(bytes);
        return function(std::string_view{characters});
    }
}

template <duration_of_rfc9581 D>
constexpr errc the_text_gives_the_time(std::string_view text, std::chrono::sys_time<D> &value) noexcept
{
    const std::optional<date_time_in_a_text> found = date_time_of(text, date_time_of_rfc4287);
    if (!found) [[unlikely]]
        return errc::invalid_argument;
    std::uint64_t units = 0;
    D since{};
    if (!the_digits_give_the_units(found->digits_of_the_fraction, units_of_a_second_of<D>, units) ||
        !the_seconds_and_the_fraction_give_the_duration(
            {found->instant().time_since_epoch().count(), static_cast<std::int64_t>(units)}, since))
        [[unlikely]]
        return errc::result_out_of_range;
    value = std::chrono::sys_time<D>{since};
    return errc{};
}

constexpr errc the_text_gives_the_time(std::string_view text, std::chrono::year_month_day &value) noexcept
{
    characters_to_read rest{text};
    const std::optional<std::chrono::year_month_day> found = take_the_full_date(rest);
    if (!found || !rest.is_at_the_end()) [[unlikely]]
        return errc::invalid_argument;
    value = *found;
    return errc{};
}

template <source_of_heads S, class Report>
CBOR_COLD constexpr S
read_the_head_behind_a_rare_tag(S at, head &found, typename S::whole encoded,
                                Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    if constexpr (std::same_as<Report, no_report>)
        return read_head(std::move(at), found);
    else
        return read_head_or_report(std::move(at), found, encoded, report);
}

template <source_of_heads S, class T, class Report>
CBOR_COLD constexpr S read_the_text_of_a_time(S at, T &value, typename S::whole encoded,
                                              Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    const std::size_t place_of_the_text = place_in(encoded, at);
    head found{};
    at = read_the_head_behind_a_rare_tag(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (found.major != major_type::text_string) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_text);
        return {};
    }
    const content_and_rest_of<S> text =
        split_at_or_report_the_end(std::move(at), found.argument, encoded, report);
    if (!text.rest()) [[unlikely]]
        return {};
    const errc error = with_the_characters_of(text.front(), [&value](std::string_view characters) {
        return the_text_gives_the_time(characters, value);
    });
    if (error != errc{}) [[unlikely]] {
        report(error, place_of_the_text);
        return {};
    }
    return text.rest();
}

template <source_of_heads S, duration_of_rfc9581 D, class Report>
CBOR_COLD constexpr S
read_the_seconds_since_the_epoch(S at, std::chrono::sys_time<D> &value, typename S::whole encoded,
                                 Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    const std::size_t place_of_the_number = place_in(encoded, at);
    head found{};
    at = read_the_head_behind_a_rare_tag(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    std::int64_t seconds = 0;
    D since{};
    const bool is_a_float = is_a_floating_point_number(found);
    const bool is_read = is_a_float ? the_float_gives_the_nearest_duration(found, since)
                                    : the_head_gives_the_signed_integer(found, seconds) &&
                                          the_seconds_and_the_fraction_give_the_duration({seconds, 0}, since);
    if (!is_read) [[unlikely]] {
        report(is_a_float || takes<std::int64_t>(found) ? errc::result_out_of_range : errc::incorrect_type,
               place_of_the_number);
        return {};
    }
    value = std::chrono::sys_time<D>{since};
    return at;
}

template <source_of_heads S, extended_time_or_duration T, class Report>
constexpr S read_behind_the_tag_of_rfc9581(S at, T &value, typename S::whole encoded,
                                           Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    const std::size_t place_of_the_map = place_in(encoded, at);
    parts_of_an_extended_time parts{};
    at = read_the_map_of_an_extended_time(std::move(at), parts, encoded, report);
    if (!at) [[unlikely]]
        return {};
    typename duration_of_the_extended_type<T>::type duration{};
    if (!the_parts_give_the_duration(parts, duration)) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_map);
        return {};
    }
    value = T{duration};
    return at;
}

template <source_of_heads S, class T, class Report>
CBOR_COLD constexpr S read_behind_a_rare_tag(S at, std::uint64_t number_of_the_tag, T &value,
                                             std::size_t place_of_the_tag, typename S::whole encoded,
                                             Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    if (number_of_the_tag == tag_of_an_epoch_based_time)
        return read_the_seconds_since_the_epoch(std::move(at), value, encoded, report);
    if (number_of_the_tag == tag_of_a_date_time_in_a_text)
        return read_the_text_of_a_time(std::move(at), value, encoded, report);
    report(errc::incorrect_type, place_of_the_tag);
    return {};
}

template <source_of_heads S, class T>
CBOR_COLD CBOR_NOINLINE constexpr S
read_behind_a_rare_tag(S at, std::uint64_t number_of_the_tag,
                       T &value) noexcept(gives_heads_with_no_exception<S>)
{
    no_report report;
    return read_behind_a_rare_tag(std::move(at), number_of_the_tag, value, 0, typename S::whole{}, report);
}

template <source_of_heads S, extended_time_or_duration T, class Report>
constexpr S read_the_extended_type(S at, T &value, typename S::whole encoded,
                                   Report &report) noexcept(gives_heads_with_no_exception<S>)
{
    const std::size_t place_of_the_tag = place_in(encoded, at);
    head tag{};
    at = read_head_or_report(std::move(at), tag, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (tag.major != major_type::tag || tag.argument != tag_of_the_extended_type<T>) [[unlikely]] {
        if constexpr (is_an_extended_time<T>) {
            if (tag.major == major_type::tag) {
                if constexpr (std::same_as<Report, no_report>)
                    return read_behind_a_rare_tag(std::move(at), tag.argument, value);
                else
                    return read_behind_a_rare_tag(std::move(at), tag.argument, value, place_of_the_tag,
                                                  encoded, report);
            }
        }
        report(errc::incorrect_type, place_of_the_tag);
        return {};
    }
    return read_behind_the_tag_of_rfc9581(std::move(at), value, encoded, report);
}

template <source_of_heads S>
constexpr S read_behind_the_tag(S at,
                                std::chrono::sys_seconds &value) noexcept(gives_heads_with_no_exception<S>)
{
    head found{};
    S next = read_head(std::move(at), found);
    std::int64_t seconds{};
    if (!next || !the_head_gives_whole_seconds(found, seconds)) [[unlikely]]
        return {};
    value = std::chrono::sys_seconds{std::chrono::seconds{seconds}};
    return next;
}

template <source_of_heads S>
constexpr S read_behind_the_tag(S at,
                                std::chrono::year_month_day &value) noexcept(gives_heads_with_no_exception<S>)
{
    std::int64_t days{};
    S next = read(std::move(at), days);
    if (!next || !the_days_give_a_date(days)) [[unlikely]]
        return {};
    value = std::chrono::year_month_day{
        std::chrono::sys_days{std::chrono::days{static_cast<std::chrono::days::rep>(days)}}};
    return next;
}

template <source_of_heads S>
CBOR_COLD constexpr S read_the_whole_seconds_of_an_extended_time(
    S at, std::chrono::sys_seconds &value) noexcept(gives_heads_with_no_exception<S>)
{
    no_report report;
    parts_of_an_extended_time parts{};
    at = read_the_map_of_an_extended_time(std::move(at), parts, typename S::whole{}, report);
    if (!at || parts.fraction != 0) [[unlikely]]
        return {};
    value = std::chrono::sys_seconds{std::chrono::seconds{parts.seconds}};
    return at;
}

template <source_of_heads S, tagged_standard_type T>
constexpr S read(S at, T &value) noexcept(gives_heads_with_no_exception<S>)
{
    head found{};
    at = read_head(std::move(at), found);
    if (found.major != major_type::tag) [[unlikely]]
        return {};
    if (found.argument == tag_of_the_standard_type<T>) [[likely]]
        return read_behind_the_tag(std::move(at), value);
    if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        if (found.argument == tag_of_an_extended_time)
            return read_the_whole_seconds_of_an_extended_time(std::move(at), value);
    }
    if (found.argument == tag_of_the_text_of<T>) {
        no_report report;
        return read_the_text_of_a_time(std::move(at), value, typename S::whole{}, report);
    }
    return {};
}

template <source_of_heads S, extended_time_or_duration T>
constexpr S read(S at, T &value) noexcept(gives_heads_with_no_exception<S>)
{
    no_report report;
    return read_the_extended_type(std::move(at), value, typename S::whole{}, report);
}

template <tagged_standard_type T, class Whole>
CBOR_COLD constexpr decode_result find_the_error_behind_the_tag(Whole encoded)
{
    const std::size_t place_of_the_content = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    head found{};
    std::ignore = read_head(start_at(encoded), found);
    const bool is_a_number = takes<std::int64_t>(found) ||
                             (std::same_as<T, std::chrono::sys_seconds> && is_a_floating_point_number(found));
    return {place_of_the_content, is_a_number ? errc::result_out_of_range : errc::incorrect_type};
}

template <tagged_standard_type T, class Whole>
CBOR_COLD constexpr decode_result find_the_error_of_a_standard_type(Whole encoded)
{
    const std::size_t place_of_the_tag = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    head found{};
    auto behind_the_tag = read_head(start_at(encoded), found);
    if (found.major == major_type::tag && found.argument == tag_of_the_text_of<T>) {
        T probe{};
        report_of_the_error report;
        std::ignore = read_the_text_of_a_time(std::move(behind_the_tag), probe, encoded, report);
        return report.found;
    }
    if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        if (found.major == major_type::tag && found.argument == tag_of_an_extended_time) {
            const std::size_t place_of_the_map = place_in(encoded, behind_the_tag);
            parts_of_an_extended_time parts{};
            report_of_the_error report;
            if (!read_the_map_of_an_extended_time(std::move(behind_the_tag), parts, encoded, report))
                return report.found;
            return {place_of_the_map, errc::result_out_of_range};
        }
    }
    const auto content = read_the_tag_number(start_at(encoded), tag_of_the_standard_type<T>);
    if (!content)
        return {place_of_the_tag, errc::incorrect_type};
    const std::size_t place_of_the_content = place_in(encoded, content);
    const decode_result inside = find_the_error_behind_the_tag<T>(encoded.subspan(place_of_the_content));
    return {place_of_the_content + inside.offset, inside.ec};
}

template <class S> constexpr void append(S &sink, const std::chrono::sys_seconds &value)
{
    sink.put(head_in_shortest_form(major_type::tag, tag_of_an_epoch_based_time).used());
    append(sink, std::int64_t{value.time_since_epoch().count()});
}

template <bool HasItsTag, class S, extended_time_or_duration T>
constexpr void append_the_extended_type(S &sink, const T &value)
{
    using D = typename duration_of_the_extended_type<T>::type;
    D since{};
    if constexpr (is_an_extended_time<T>)
        since = value.time_since_epoch();
    else
        since = value;
    const seconds_and_fraction parts = seconds_and_fraction_of(since);
    if constexpr (HasItsTag)
        sink.put_head(head_as_two_words(major_type::tag, tag_of_the_extended_type<T>));
    sink.put_head(head_as_two_words(major_type::map, count_of_pairs_of_rfc9581<D>));
    sink.put_head(head_as_two_words(major_type::unsigned_integer, key_of_the_base_time));
    append(sink, parts.seconds);
    if constexpr (has_a_fraction_on_the_wire<D>) {
        sink.put_head(
            head_as_two_words(major_type::negative_integer, argument_of_the_key_of_the_fraction_of<D>));
        sink.put_head(head_as_two_words(major_type::unsigned_integer,
                                        std::clamp<std::uint64_t>(static_cast<std::uint64_t>(parts.fraction),
                                                                  0, units_of_a_second_of<D> - 1)));
    }
}

template <class S, extended_time_or_duration T> constexpr void append(S &sink, const T &value)
{
    append_the_extended_type<true>(sink, value);
}

template <class S> constexpr void append(S &sink, const std::chrono::year_month_day &value)
{
    if (!value.ok()) [[unlikely]] {
        sink.has_a_date_that_is_no_date = true;
        return;
    }
    sink.put(head_in_shortest_form(major_type::tag, tag_of_the_days_since_the_epoch).used());
    append(sink, saturating_days(std::chrono::sys_days{value}.time_since_epoch().count()));
}

} // namespace cbor::detail

#endif
