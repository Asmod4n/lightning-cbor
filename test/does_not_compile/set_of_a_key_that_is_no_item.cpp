// A pointer is no data item. A set of pointers has no form on the wire, so its encode does not compile, and the
// concept of a data item must say so at the call.
#include <cbor/structs.hpp>

#include <cstdint>
#include <set>
#include <vector>

#ifdef WRONG_USE
using key = const std::uint32_t *;
#else
using key = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::set<key> &value)
{
    cbor::structs::encode(out, value);
}
