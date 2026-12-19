// A bracketed selection ends with "]" (RFC 9535, section 2.5.1). A path that ends after an index is no query, so
// it must not compile; the closed bracket must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[1">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$[1]">(encoded, number);
#endif
    return r ? number : 0;
}
