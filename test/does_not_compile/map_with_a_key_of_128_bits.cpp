// A key of 128 bits has two forms on the wire, a basic integer and a bignum, and the library has no test yet that
// two such keys of one value are found as one. Until then such a map must not compile; a key of 64 bits must.
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <map>
#include <variant>
#include <vector>

__extension__ typedef unsigned __int128 wide;

struct record {
#ifdef WRONG_USE
    std::map<wide, std::uint32_t> numbers;
#else
    std::map<std::uint64_t, std::uint32_t> numbers;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
