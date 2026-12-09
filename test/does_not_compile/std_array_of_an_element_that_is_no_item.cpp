// A pointer is no data item. A std::array of pointers has no form on the wire, so its encode does not compile,
// and the concept of a data item must say so at the call.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t *;
#else
using element = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::array<element, 2> &value)
{
    cbor::structs::encode(out, value);
}
