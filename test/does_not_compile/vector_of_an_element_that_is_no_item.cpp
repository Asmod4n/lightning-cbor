// A pointer is no data item. A vector of pointers has no form on the wire, so its encode does not compile, and
// the concept of a data item must say so at the call and not deep inside the library.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t *;
#else
using element = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::vector<element> &value)
{
    cbor::structs::encode(out, value);
}
