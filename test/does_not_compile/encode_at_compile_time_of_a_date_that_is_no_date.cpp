// encode throws for a std::chrono::year_month_day that is no date of the calendar. The compiler cannot throw at
// run time for a value it encodes itself, so such a value must not compile; a date of the calendar must.
#include <cbor/structs.hpp>

#include <chrono>

struct record {
    std::chrono::year_month_day day;
};
#ifdef WRONG_USE
constexpr record value{std::chrono::year{2025} / std::chrono::month{2} / std::chrono::day{30}};
#else
constexpr record value{std::chrono::year{2025} / std::chrono::month{2} / std::chrono::day{28}};
#endif

std::size_t use()
{
    return cbor::structs::encode<value>().size();
}
