// A std::variant chooses its alternative by the tag of the item. A big integer is a basic integer with no tag
// for a small value and a bignum with tag 2 or 3 for a large one, so no tag selects it, and it must not compile
// as an alternative.
#include <cbor/structs.hpp>

#include <chrono>
#include <variant>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::variant<std::chrono::sys_seconds, mpz_class> choice;
#else
    std::variant<std::chrono::sys_seconds, std::chrono::year_month_day> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
