// A name selector can hold an escape (RFC 9535, section 2.3.1.1). This version does not read escapes, so such a
// path must not compile; the name with no escape must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$['a\\'b']">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$['ab']">(encoded, number);
#endif
    return r ? number : 0;
}
