// The date and the time of the literal dt: draft-ietf-cbor-edn-literals-29, section 3.2, and RFC 3339.
// https://www.rfc-editor.org/rfc/rfc3339
#ifndef CBOR_SRC_EDN_TIME_HPP
#define CBOR_SRC_EDN_TIME_HPP

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace cbor::detail::edn
{

inline constexpr std::int64_t first_second_of_the_year_0000 =
    std::chrono::sys_seconds{std::chrono::sys_days{std::chrono::year{0} / 1 / 1}}.time_since_epoch().count();
inline constexpr std::int64_t last_second_of_the_year_9999 =
    std::chrono::sys_seconds{std::chrono::sys_days{std::chrono::year{10000} / 1 / 1}}
        .time_since_epoch()
        .count() -
    1;

constexpr bool is_a_fraction_of_zero(std::string_view digits) noexcept
{
    return digits.find_first_not_of('0') == std::string_view::npos;
}

constexpr std::string one_minus_the_fraction(std::string digits)
{
    const std::size_t place_of_the_last = digits.find_last_not_of('0');
    if (place_of_the_last == std::string::npos)
        return digits;
    const std::span<char> up_to_the_last = std::span{digits}.first(place_of_the_last + 1);
    for (char &digit : up_to_the_last)
        digit = static_cast<char>('0' + ('9' - digit));
    ++up_to_the_last.back();
    return digits;
}

} // namespace cbor::detail::edn

#endif
