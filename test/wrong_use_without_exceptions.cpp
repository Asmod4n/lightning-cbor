// Where exceptions are off, a wrong use ends the process (the rule "Wrong use fails loudly and safely"). This
// program is built with -fno-exceptions. With no WRONG_USE it encodes valid values and ends with 0. With
// WRONG_USE 1 it encodes a date that does not exist, where encode throws std::invalid_argument when exceptions
// are on. With WRONG_USE 2 it encodes an item of more bytes than a std::uint32_t counts, where encode throws
// std::length_error when exceptions are on. In both cases the process must end before main returns.
#include <cbor/chrono.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct holds_views_of_texts {
    std::vector<std::string_view> texts;
};

}
CBOR_DEFINE_TYPE(holds_views_of_texts, 2010);

int main()
{
    std::vector<std::byte> destination;
    cbor::structs::encode(destination, std::chrono::year_month_day{std::chrono::year{2026}, std::chrono::month{2},
                                                                   std::chrono::day{28}});
    const std::string one_text(65536, 'x');
#if WRONG_USE == 1
    cbor::structs::encode(destination, std::chrono::year_month_day{std::chrono::year{2026}, std::chrono::month{2},
                                                                   std::chrono::day{30}});
#elif WRONG_USE == 2
    cbor::schema::encode(destination, holds_views_of_texts{std::vector<std::string_view>(65537, one_text)});
#else
    cbor::schema::encode(destination, holds_views_of_texts{std::vector<std::string_view>(2, one_text)});
#endif
    return 0;
}
