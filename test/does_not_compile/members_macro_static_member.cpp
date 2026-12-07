// A static member is no part of an object, so the list must not name one.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint8_t own = 0;
    static inline std::uint8_t shared = 0;
#ifdef WRONG_USE
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own, shared)
#else
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
#endif
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
