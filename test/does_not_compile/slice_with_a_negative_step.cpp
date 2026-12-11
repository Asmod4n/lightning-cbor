// A slice with a negative step selects in reverse order (RFC 9535, section 2.3.4.2). The walk of this version
// goes forward only, so such a path must not compile; the same slice with a step above zero must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint64_t use(const std::vector<std::byte> &encoded)
{
    std::uint64_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[5:1:-2]">(encoded, [&](std::uint32_t number) { sum += number; });
#else
    auto r = cbor::structs::at_path<"$[1:5:2]">(encoded, [&](std::uint32_t number) { sum += number; });
#endif
    return r ? sum : 0;
}
