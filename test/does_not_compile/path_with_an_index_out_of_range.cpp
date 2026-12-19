// An index lies in the I-JSON range, at most 2^53 - 1 (RFC 9535, section 2.1). One more is no query, so it must
// not compile; the largest index must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[9007199254740992]">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$[9007199254740991]">(encoded, number);
#endif
    return r ? number : 0;
}
