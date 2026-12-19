// A filter selector "?" tests each child (RFC 9535, section 2.3.5). This version does not read filters, so such a
// path must not compile; an index selector must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[?@.a]">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$[0]">(encoded, number);
#endif
    return r ? number : 0;
}
