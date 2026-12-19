// An integer of a query has no leading zero (RFC 9535, section 2.3.3.1, the rule int). "01" is no query, so it
// must not compile; "1" must.
#include <cbor/path.hpp>

#include <cstdint>
#include <vector>

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[01]">(encoded, number);
#else
    auto r = cbor::structs::at_path<"$[1]">(encoded, number);
#endif
    return r ? number : 0;
}
