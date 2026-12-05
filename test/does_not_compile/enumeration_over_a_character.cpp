// A character type is no integer of CBOR in this library, so an enumeration over char must not compile as a
// data item; one over std::uint8_t must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

#ifdef WRONG_USE
enum class letter : char { a = 'a' };
#else
enum class letter : std::uint8_t { a = 'a' };
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, letter::a);
}
