// An aggregate or an enumeration with no description already has no tag. CBOR_DEFINE_TYPE with cbor::untagged
// would be a second way to write nothing, so it must not compile; a tag number must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(record, cbor::untagged);
#else
CBOR_DEFINE_TYPE(record, 3707);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
