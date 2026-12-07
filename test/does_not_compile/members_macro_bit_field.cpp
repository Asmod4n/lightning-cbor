// A bit-field has no address and no reference to it exists, so the library cannot fill one. With reflection the
// library says so; without, the compiler refuses the pointer to the member.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::uint8_t own : 3 = 0;
#else
    std::uint8_t own = 0;
#endif
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
