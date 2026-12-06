// Only decode makes a cbor::bignum. A program writes a large number through an integer of 128 bits, so an
// encode of a cbor::bignum must not compile; an encode of the integer must.
#include <cbor/structs.hpp>

#include <vector>

#ifdef WRONG_USE
using number = cbor::bignum;
#else
__extension__ typedef unsigned __int128 number;
#endif

void use(std::vector<std::byte> &encoded, const number &value)
{
    cbor::structs::encode(encoded, value);
}
