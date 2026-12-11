// A pair of braces in a path is empty, as the plain replacement field of std::format is. Braces with a number
// in them must not compile; the empty pair must.
#include <cbor/path.hpp>

#include <vector>

bool use(const std::vector<std::byte> &encoded, std::uint32_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[{0}]">(encoded, value, 1);
#else
    auto r = cbor::structs::at_path<"$[{}]">(encoded, value, 1);
#endif
    return !r;
}
