// A bracketed selection can hold several selectors (RFC 9535, section 2.5.1). This version reads one selector in
// a bracket, so such a path must not compile; a bracket with one selector must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[0,1]">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$[0]">(encoded, number);
#endif
    return r ? number : 0;
}
