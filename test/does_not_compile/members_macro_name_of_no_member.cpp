// A name in the list that names no member is a mistake of the user, and it must not compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint8_t own = 0;
#ifdef WRONG_USE
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own, other)
#else
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
#endif
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
