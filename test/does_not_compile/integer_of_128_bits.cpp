// The readers and the writers of an integer hold 64 bits. An integer of 128 bits that went through them lost its
// upper half with no word: the value 2^64 + 5 was written as the one byte 05. So such a value must not compile
// as a data item until the library reads and writes it whole; an integer of 64 bits must compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

#ifdef WRONG_USE
__extension__ typedef unsigned __int128 number;
#else
using number = std::uint64_t;
#endif

void use(std::vector<std::byte> &encoded, number value)
{
    cbor::structs::encode(encoded, value);
}
