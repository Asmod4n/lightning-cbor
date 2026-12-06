// A big integer has two forms on the wire, a basic integer and a bignum, and the library has no test that two
// such keys of one value are found as one. So a map with such a key must not compile; a key of 64 bits must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <map>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::map<mpz_class, std::uint32_t> numbers;
#else
    std::map<std::uint64_t, std::uint32_t> numbers;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
