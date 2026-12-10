// The head of an item selects the alternative of a std::variant. A big integer of a library and a signed integer
// both take major type 1, so no head tells them apart, and the variant must not compile. A big integer beside a
// time must compile.
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <variant>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::variant<std::int64_t, mpz_class> choice;
#else
    std::variant<std::chrono::sys_seconds, mpz_class> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
