// A path with a wildcard may name several items, so its value is a function that takes each of them. One
// value of the type of an item must not compile there; a function must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint64_t use(const std::vector<std::byte> &encoded)
{
    std::uint64_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.cars[*].cc">(encoded, sum);
#else
    auto r = cbor::structs::at_path<"$.cars[*].cc">(encoded, [&](std::uint32_t cc) { sum += cc; });
#endif
    return r ? sum : 0;
}
