// CBOR_DEFINE_TYPE_INTRUSIVE is a friend of its class, and a derived class does not inherit it: a derived class
// with no list of its own would write the members of its base and lose its own, so it must not compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct listed {
    std::uint8_t of_the_base = 0;
    CBOR_DEFINE_TYPE_INTRUSIVE(listed, of_the_base)
};
#ifdef WRONG_USE
struct record : listed {
    std::uint8_t own = 0;
};
#else
struct record : listed {
    std::uint8_t own = 0;
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
};
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
