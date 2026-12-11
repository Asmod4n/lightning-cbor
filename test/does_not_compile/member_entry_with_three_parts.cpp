// An entry with a tag is exactly (member, tag). A third part has no meaning, so it must not compile; an entry of
// two parts must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 3741, 3742));
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 3741));
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
