// A pointer is no data item. A tuple with a pointer has no form on the wire, so it does not compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <tuple>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t *;
#else
using element = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::tuple<bool, element> &value)
{
    cbor::structs::encode(out, value);
}
