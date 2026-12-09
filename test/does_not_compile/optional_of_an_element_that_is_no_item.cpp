// A pointer is no data item. A std::optional of a pointer has no form on the wire, so its decode does not
// compile, and the concept of a data item must say so at the call.
#include <cbor/structs.hpp>

#include <cstdint>
#include <optional>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t *;
#else
using element = std::uint32_t;
#endif

bool use(const std::vector<std::byte> &encoded, std::optional<element> &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
