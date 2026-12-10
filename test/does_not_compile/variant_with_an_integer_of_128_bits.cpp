// The head of an item selects the alternative of a std::variant. Two unsigned integers both take major type 0,
// so no head tells them apart, and the variant must not compile. An integer of 128 bits beside a time must
// compile.
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <variant>
#include <vector>

__extension__ typedef unsigned __int128 wide;

struct record {
#ifdef WRONG_USE
    std::variant<std::uint64_t, wide> choice;
#else
    std::variant<std::chrono::sys_seconds, wide> choice;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
