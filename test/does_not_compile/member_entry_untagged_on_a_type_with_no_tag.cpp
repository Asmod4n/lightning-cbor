// (member, cbor::untagged) takes the tag of the member's type away. A type with no tag has nothing to take away,
// so the entry would be a second way to write nothing and must not compile; on a type with a tag it must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct inner {
    std::uint32_t id = 0;
};
CBOR_DEFINE_TYPE(inner, 3743);
struct record {
    std::uint32_t id = 0;
    inner part;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, cbor::untagged), part);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, id, (part, cbor::untagged));
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
