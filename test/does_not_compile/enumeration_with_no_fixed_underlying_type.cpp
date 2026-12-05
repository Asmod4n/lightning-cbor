// An enumeration is written as its underlying type, so that type is fixed by the declaration. An enumeration
// with no fixed underlying type must not compile; the same one with a fixed type must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

#ifdef WRONG_USE
enum color { red, green };
#else
enum color : std::uint8_t { red, green };
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, green);
}
