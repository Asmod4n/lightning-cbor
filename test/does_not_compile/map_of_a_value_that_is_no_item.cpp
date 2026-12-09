// A pointer is no data item. A map whose values are pointers has no form on the wire, so its decode does not
// compile, and the concept of a data item must say so at the call.
#include <cbor/structs.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#ifdef WRONG_USE
using mapped = const std::uint32_t *;
#else
using mapped = std::uint32_t;
#endif

bool use(const std::vector<std::byte> &encoded, std::map<std::string, mapped> &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
