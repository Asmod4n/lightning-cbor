// An element of a tuple is filled when the tuple is read, so an element of a const type cannot be read. The
// tuple is refused where it is written too, so that no program writes what it cannot read back.
#include <cbor/structs.hpp>

#include <cstdint>
#include <tuple>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t;
#else
using element = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::tuple<element, bool> &value)
{
    cbor::structs::encode(out, value);
}
