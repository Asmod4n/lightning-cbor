// A tuple of references, as std::tie makes it, owns no element. It is refused, and the tuple of values is taken.
#include <cbor/structs.hpp>

#include <cstdint>
#include <tuple>
#include <vector>

#ifdef WRONG_USE
using element = const std::uint32_t &;
#else
using element = std::uint32_t;
#endif

void use(std::vector<std::byte> &out, const std::tuple<element, element> &value)
{
    cbor::structs::encode(out, value);
}
