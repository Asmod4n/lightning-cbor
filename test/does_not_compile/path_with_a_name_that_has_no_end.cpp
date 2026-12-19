// A string literal of a name selector ends with its quote (RFC 9535, section 2.3.1.1). A path with no closing
// quote is no query, so it must not compile; the closed name must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$['a">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$['a']">(encoded, number);
#endif
    return r ? number : 0;
}
