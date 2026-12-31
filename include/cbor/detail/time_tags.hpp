// The tags of the times and the durations, and the trait that says which type is one (RFC 8949,
// section 3.4.2; RFC 8943; RFC 9581). cbor/chrono.hpp names the types of the standard library for the trait.
// https://www.rfc-editor.org/rfc/rfc9581
#ifndef CBOR_DETAIL_TIME_TAGS_HPP
#define CBOR_DETAIL_TIME_TAGS_HPP

#include <compare>
#include <cstdint>
#include <ranges>
#include <type_traits>

namespace cbor::detail
{

template <class T>
concept time_of_the_standard_library = requires {
    typename T::rep;
    typename T::period;
} || requires {
    typename T::clock;
    typename T::duration;
} || requires(const T &value) {
    value.year();
    value.month();
    value.day();
};

enum class kind_of_a_time : std::uint8_t { no_time, epoch_based_time, date, extended_time, duration };

template <class T> struct time_on_the_wire {
    static constexpr kind_of_a_time kind = kind_of_a_time::no_time;
    static constexpr bool misses_its_header = time_of_the_standard_library<T>;
};

template <class T>
concept epoch_based_time = time_on_the_wire<T>::kind == kind_of_a_time::epoch_based_time;

template <class T>
concept date = time_on_the_wire<T>::kind == kind_of_a_time::date;

template <class T>
concept tagged_standard_type = epoch_based_time<T> || date<T>;

inline constexpr std::uint64_t tag_of_an_epoch_based_time = 1;
inline constexpr std::uint64_t tag_of_the_days_since_the_epoch = 100;
template <tagged_standard_type T>
inline constexpr std::uint64_t tag_of_the_standard_type =
    epoch_based_time<T> ? tag_of_an_epoch_based_time : tag_of_the_days_since_the_epoch;

inline constexpr std::uint64_t tag_of_a_date_time_in_a_text = 0;
inline constexpr std::uint64_t tag_of_a_date_in_a_text = 1004;
template <tagged_standard_type T>
inline constexpr std::uint64_t tag_of_the_text_of =
    epoch_based_time<T> ? tag_of_a_date_time_in_a_text : tag_of_a_date_in_a_text;

template <class D>
concept duration_of_rfc9581 = time_on_the_wire<D>::kind == kind_of_a_time::duration;

template <class T>
inline constexpr bool is_an_extended_time = time_on_the_wire<T>::kind == kind_of_a_time::extended_time;

template <class T>
concept extended_time_or_duration = is_an_extended_time<T> || duration_of_rfc9581<T>;

inline constexpr std::uint64_t tag_of_an_extended_time = 1001;
inline constexpr std::uint64_t tag_of_a_duration = 1002;
template <extended_time_or_duration T>
inline constexpr std::uint64_t tag_of_the_extended_type =
    is_an_extended_time<T> ? tag_of_an_extended_time : tag_of_a_duration;

template <class T> struct duration_of_the_extended_type : std::type_identity<T> {};
template <class T>
    requires is_an_extended_time<T>
struct duration_of_the_extended_type<T> : std::type_identity<typename T::duration> {};

template <class T>
concept time_without_its_header = time_on_the_wire<T>::misses_its_header;

template <time_without_its_header T> consteval bool refuses_a_time_without_its_header() noexcept
{
    static_assert(false,
                  "cbor: a time, a date or a duration of std::chrono needs #include <cbor/chrono.hpp>");
    return false;
}

inline constexpr const char *date_is_not_valid =
    "cbor: a std::chrono::year_month_day is no date of the calendar";

inline constexpr std::uint64_t key_of_the_base_time = 1;

struct seconds_and_fraction {
    std::int64_t seconds = 0;
    std::int64_t fraction = 0;
    constexpr auto operator<=>(const seconds_and_fraction &) const noexcept = default;
};

template <duration_of_rfc9581 D>
inline constexpr std::uint64_t units_of_a_second_of = std::uint64_t{D::period::den};

template <duration_of_rfc9581 D>
inline constexpr std::int64_t greatest_fraction_of_a_second_of = std::int64_t{D::period::den} - 1;

template <duration_of_rfc9581 D> constexpr seconds_and_fraction seconds_and_fraction_of(D since) noexcept;

template <duration_of_rfc9581 D>
constexpr D duration_of_seconds_and_fraction_in_range(seconds_and_fraction parts) noexcept;

template <duration_of_rfc9581 D>
inline constexpr seconds_and_fraction least_seconds_and_fraction_of = seconds_and_fraction_of(D::min());
template <duration_of_rfc9581 D>
inline constexpr seconds_and_fraction greatest_seconds_and_fraction_of = seconds_and_fraction_of(D::max());

template <duration_of_rfc9581 D>
inline constexpr bool has_a_fraction_on_the_wire = units_of_a_second_of<D> != 1;
template <duration_of_rfc9581 D>
inline constexpr std::uint64_t count_of_pairs_of_rfc9581 = has_a_fraction_on_the_wire<D> ? 2 : 1;

constexpr std::uint64_t ten_to_the(unsigned digits) noexcept
{
    constexpr std::uint64_t ten = 10;
    std::uint64_t power = 1;
    for (unsigned i = 0; i < digits; ++i)
        power *= ten;
    return power;
}

template <duration_of_rfc9581 D>
inline constexpr std::uint64_t argument_of_the_key_of_the_fraction_of =
    static_cast<std::uint64_t>(
        std::ranges::distance(std::views::iota(0U) | std::views::take_while([](unsigned digits) {
                                  return ten_to_the(digits) < units_of_a_second_of<D>;
                              }))) -
    1;

} // namespace cbor::detail

#endif
