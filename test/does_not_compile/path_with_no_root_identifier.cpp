// A query starts with the root identifier "$" (RFC 9535, section 2.2.1). A path that starts with a segment is no
// query, so it must not compile; the same path behind "$" must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<".a">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$.a">(encoded, number);
#endif
    return r ? number : 0;
}
