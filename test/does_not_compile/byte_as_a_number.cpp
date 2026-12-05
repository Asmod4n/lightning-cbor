// A std::byte is a byte of a byte string and no number, though it is an enumeration over unsigned char. One
// std::byte as a data item must not compile; a std::uint8_t must.
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

void use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::byte{1});
#else
    cbor::structs::encode(encoded, std::uint8_t{1});
#endif
}
