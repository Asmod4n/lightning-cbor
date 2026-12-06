// A std::variant chooses its alternative by the tag of the item. An integer of 128 bits is a basic integer with
// no tag for a small value and a bignum with tag 2 or 3 for a large one, so no tag selects it, and it must not
// compile as an alternative.
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <map>
#include <variant>
#include <vector>

__extension__ typedef unsigned __int128 wide;

struct record {
#ifdef WRONG_USE
    std::variant<std::chrono::sys_seconds, wide> choice;
#else
    std::variant<std::chrono::sys_seconds, std::chrono::year_month_day> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
