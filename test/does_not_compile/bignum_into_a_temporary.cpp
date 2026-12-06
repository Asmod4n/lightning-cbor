// A cbor::bignum above 128 bits points into the input. A temporary that owns its bytes ends before the bytes
// are used, so it must not compile as that input. An integer of 128 bits holds no view and must compile.
#include <cbor/structs.hpp>

#include <vector>

#ifdef WRONG_USE
using number = cbor::bignum;
#else
__extension__ typedef unsigned __int128 number;
#endif

std::vector<std::byte> make_bytes();

bool use()
{
    number value{};
    auto r = cbor::structs::decode(make_bytes(), value);
    return !r;
}
