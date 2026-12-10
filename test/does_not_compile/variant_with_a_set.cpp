// The head of an item selects the alternative of a std::variant. A set is read from an array with no tag too, so
// a set and a vector both take an array, and the variant must not compile. A set beside a time must compile.
#include <cbor/structs.hpp>

#include <chrono>
#include <set>
#include <string>
#include <variant>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::variant<std::vector<std::string>, std::set<std::string>> choice;
#else
    std::variant<std::chrono::sys_seconds, std::set<std::string>> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
