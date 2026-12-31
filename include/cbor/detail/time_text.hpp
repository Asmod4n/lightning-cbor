// A date and a time as text (RFC 3339, section 5.6 and appendix A; RFC 4287, section 3.3).
// https://www.rfc-editor.org/rfc/rfc3339
#ifndef CBOR_DETAIL_TIME_TEXT_HPP
#define CBOR_DETAIL_TIME_TEXT_HPP

#include "characters_to_read.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace cbor::detail
{

struct form_of_a_date_time {
    std::string_view between_date_and_time;
    std::string_view letters_of_utc;
    bool follows_appendix_a;
};
inline constexpr form_of_a_date_time date_time_of_rfc3339{"Tt", "Zz", false};
inline constexpr form_of_a_date_time date_time_of_rfc4287{"T", "Z", false};
inline constexpr form_of_a_date_time date_time_of_a_log{"Tt ", "Zz", true};

struct date_time_in_a_text {
    std::chrono::sys_seconds as_the_clock_shows_it;
    std::string_view digits_of_the_fraction;
    std::optional<std::chrono::minutes> offset;
    constexpr std::chrono::sys_seconds instant() const noexcept
    {
        return as_the_clock_shows_it - offset.value_or(std::chrono::minutes{0});
    }
};

inline constexpr std::size_t digits_of_a_field = 2;

constexpr bool goes_on_with_a_digit_behind(const characters_to_read &text,
                                           std::string_view separators) noexcept
{
    characters_to_read behind = text;
    if (behind.is_at_the_end() || !separators.contains(behind.take(1).front()))
        return false;
    return !behind.is_at_the_end() && is_a_decimal_digit(behind.remaining().front());
}

constexpr bool takes_one_of(characters_to_read &text, std::string_view characters) noexcept
{
    if (text.is_at_the_end() || !characters.contains(text.remaining().front()))
        return false;
    text.take(1);
    return true;
}

constexpr std::optional<std::chrono::year_month_day> take_the_full_date(characters_to_read &text) noexcept
{
    constexpr std::size_t digits_of_a_year = 4;
    const std::optional<unsigned> year = text.take_the_number_of(digits_of_a_year);
    if (!year || !text.takes('-')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> month = text.take_the_number_of(digits_of_a_field);
    if (!month || !text.takes('-')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> day = text.take_the_number_of(digits_of_a_field);
    if (!day) [[unlikely]]
        return std::nullopt;
    const std::chrono::year_month_day date{std::chrono::year{static_cast<int>(*year)},
                                           std::chrono::month{*month}, std::chrono::day{*day}};
    return date.ok() ? std::optional{date} : std::nullopt;
}

constexpr std::optional<std::chrono::minutes> take_the_hour(characters_to_read &text) noexcept
{
    constexpr unsigned hours_of_a_day = 24;
    const std::optional<unsigned> hour = text.take_the_number_of(digits_of_a_field);
    if (!hour || *hour >= hours_of_a_day) [[unlikely]]
        return std::nullopt;
    return std::chrono::hours{*hour};
}

constexpr std::optional<std::chrono::minutes> take_the_minute(characters_to_read &text) noexcept
{
    constexpr unsigned minutes_of_an_hour = 60;
    const std::optional<unsigned> minute = text.take_the_number_of(digits_of_a_field);
    if (!minute || *minute >= minutes_of_an_hour) [[unlikely]]
        return std::nullopt;
    return std::chrono::minutes{*minute};
}

constexpr bool takes_the_offset(characters_to_read &text, form_of_a_date_time form,
                                std::optional<std::chrono::minutes> &offset) noexcept
{
    offset = std::nullopt;
    if (takes_one_of(text, form.letters_of_utc)) {
        offset = std::chrono::minutes{0};
        return true;
    }
    if (form.follows_appendix_a && !goes_on_with_a_digit_behind(text, "+-"))
        return true;
    const bool is_west = text.is_at('-');
    if (!takes_one_of(text, "+-")) [[unlikely]]
        return false;
    const std::optional<std::chrono::minutes> hour = take_the_hour(text);
    if (!hour) [[unlikely]]
        return false;
    const bool has_a_colon =
        (!form.follows_appendix_a || goes_on_with_a_digit_behind(text, ":")) && text.takes(':');
    const bool has_a_minute =
        has_a_colon || (!text.is_at_the_end() && is_a_decimal_digit(text.remaining().front()));
    if (!form.follows_appendix_a && !has_a_colon) [[unlikely]]
        return false;
    const std::optional<std::chrono::minutes> minute =
        has_a_minute ? take_the_minute(text) : std::chrono::minutes{0};
    if (!minute) [[unlikely]]
        return false;
    offset = is_west ? -(*hour + *minute) : *hour + *minute;
    return true;
}

constexpr bool is_the_start_of_a_month(std::chrono::sys_seconds instant) noexcept
{
    const auto day = std::chrono::floor<std::chrono::days>(instant);
    return day == instant && std::chrono::year_month_day{day}.day() == std::chrono::day{1};
}

constexpr std::optional<date_time_in_a_text> take_the_date_time(characters_to_read &text,
                                                                form_of_a_date_time form) noexcept
{
    constexpr unsigned second_that_leaps = 60;
    const std::optional<std::chrono::year_month_day> date = take_the_full_date(text);
    if (!date || !takes_one_of(text, form.between_date_and_time)) [[unlikely]]
        return std::nullopt;
    const std::optional<std::chrono::minutes> hour = take_the_hour(text);
    if (!hour || !text.takes(':')) [[unlikely]]
        return std::nullopt;
    const std::optional<std::chrono::minutes> minute = take_the_minute(text);
    if (!minute) [[unlikely]]
        return std::nullopt;
    std::optional<unsigned> second{0};
    std::string_view fraction;
    if (!form.follows_appendix_a || goes_on_with_a_digit_behind(text, ":")) {
        second = text.takes(':') ? text.take_the_number_of(digits_of_a_field) : std::nullopt;
        if (!second || *second > second_that_leaps) [[unlikely]]
            return std::nullopt;
        if (goes_on_with_a_digit_behind(text, form.follows_appendix_a ? ".," : ".")) {
            text.take(1);
            fraction = text.take_while(is_a_decimal_digit);
        }
    } else if (goes_on_with_a_digit_behind(text, ".,")) [[unlikely]] {
        return std::nullopt;
    }
    date_time_in_a_text found{std::chrono::sys_days{*date} + *hour + *minute + std::chrono::seconds{*second},
                              fraction, std::nullopt};
    if (!takes_the_offset(text, form, found.offset) || is_at_a_word(text)) [[unlikely]]
        return std::nullopt;
    if (*second == second_that_leaps && found.offset && !is_the_start_of_a_month(found.instant()))
        [[unlikely]]
        return std::nullopt;
    return found;
}

constexpr std::optional<date_time_in_a_text> date_time_of(std::string_view text,
                                                          form_of_a_date_time form) noexcept
{
    characters_to_read rest{text};
    const std::optional<date_time_in_a_text> found = take_the_date_time(rest, form);
    return rest.is_at_the_end() ? found : std::nullopt;
}

constexpr bool the_digits_give_the_units(std::string_view digits, std::uint64_t units_of_a_second,
                                         std::uint64_t &units) noexcept
{
    constexpr std::uint64_t ten = 10;
    std::uint64_t units_of_the_digit = units_of_a_second;
    units = 0;
    for (const char digit : digits) {
        units_of_the_digit /= ten;
        if (units_of_the_digit == 0 && digit != '0') [[unlikely]]
            return false;
        units += units_of_the_digit * static_cast<std::uint64_t>(digit - '0');
    }
    return true;
}

inline constexpr std::chrono::seconds longer_than_each_duration =
    std::chrono::floor<std::chrono::seconds>(std::chrono::nanoseconds::max()) + std::chrono::seconds{1};

constexpr std::optional<std::chrono::seconds> take_the_duration(characters_to_read &text) noexcept
{
    struct unit {
        char letter;
        std::chrono::seconds length;
    };
    constexpr std::array units_of_a_date{unit{'W', std::chrono::weeks{1}}, unit{'D', std::chrono::days{1}}};
    constexpr std::array units_of_a_time{unit{'H', std::chrono::hours{1}}, unit{'M', std::chrono::minutes{1}},
                                         unit{'S', std::chrono::seconds{1}}};
    std::chrono::seconds sum{0};
    const auto takes_the_units = [&text, &sum](std::span<const unit> units) {
        bool has_one = false;
        for (const unit &next : units) {
            characters_to_read behind = text;
            std::int64_t count = 0;
            const std::errc error = number_of_the_digits(behind.take_while(is_a_decimal_digit), count);
            if (error == std::errc::invalid_argument || !behind.takes(next.letter))
                continue;
            text = behind;
            sum += next.length * (error == std::errc{} ? std::min(count, longer_than_each_duration.count())
                                                       : longer_than_each_duration.count());
            has_one = true;
        }
        return has_one;
    };
    if (!text.takes('P')) [[unlikely]]
        return std::nullopt;
    const bool has_a_date = takes_the_units(units_of_a_date);
    const bool has_a_time = text.takes('T');
    if ((has_a_time ? !takes_the_units(units_of_a_time) : !has_a_date) || is_at_a_word(text)) [[unlikely]]
        return std::nullopt;
    return sum;
}

} // namespace cbor::detail

#endif
