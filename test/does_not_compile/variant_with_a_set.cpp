// A std::variant chooses its alternative by the tag of the item. A set has tag 258, but an array with no tag
// is read as a set too, so the tag does not select it, and a set as an alternative must not compile.
#include <cbor/structs.hpp>

#include <chrono>
#include <set>
#include <string>
#include <variant>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::variant<std::chrono::sys_seconds, std::set<std::string>> choice;
#else
    std::variant<std::chrono::sys_seconds, std::chrono::year_month_day> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
