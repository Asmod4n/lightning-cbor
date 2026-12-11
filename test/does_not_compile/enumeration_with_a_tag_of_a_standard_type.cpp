// Tag 1 belongs to a point in time of the standard library. An enumeration with tag 1 would be read as a time by
// any other decoder, so it must not compile; the same enumeration with a free tag must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

enum class colour : std::uint8_t { red = 1, green = 2 };
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(colour, 1);
#else
CBOR_DEFINE_TYPE(colour, 3605);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, colour::green);
}
