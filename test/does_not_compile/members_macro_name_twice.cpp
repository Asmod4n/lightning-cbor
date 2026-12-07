// A member that stands twice in the list would be two equal keys of one map, which RFC 8949 section 5.6 calls
// not valid.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint8_t own = 0;
#ifdef WRONG_USE
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own, own)
#else
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
#endif
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
