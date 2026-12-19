// A descendant segment ".." selects at every depth (RFC 9535, section 2.5.2). This version reads child segments
// only, so such a path must not compile; the same name as a child segment must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$..a">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$.a">(encoded, number);
#endif
    return r ? number : 0;
}
