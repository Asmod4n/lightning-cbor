// Tag 1 belongs to a type of the standard library (an epoch-based time, RFC 8949 section 3.4.2). A member that
// takes it would be read as a time by any decoder, so it must not compile; a tag for the user must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 1));
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 3741));
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
