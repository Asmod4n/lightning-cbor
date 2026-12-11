// A path with no wildcard and no slice names one item, and at_path fills a value with it. A function as that
// value must not compile; with a wildcard in the path it must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint64_t use(const std::vector<std::byte> &encoded)
{
    std::uint64_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.cars[0].cc">(encoded, [&](std::uint32_t cc) { sum += cc; });
#else
    auto r = cbor::structs::at_path<"$.cars[*].cc">(encoded, [&](std::uint32_t cc) { sum += cc; });
#endif
    return r ? sum : 0;
}
