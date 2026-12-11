// Plain CBOR does not say as what an item is read: the type of the one parameter of the function says it. A
// function whose parameter has no one type must not compile; a function with a typed parameter must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint64_t use(const std::vector<std::byte> &encoded)
{
    std::uint64_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[*]">(encoded, [&](auto number) { sum += number; });
#else
    auto r = cbor::structs::at_path<"$[*]">(encoded, [&](std::uint32_t number) { sum += number; });
#endif
    return r ? sum : 0;
}
