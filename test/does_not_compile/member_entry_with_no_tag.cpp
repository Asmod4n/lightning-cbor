// An entry in parentheses names a tag. (member) alone names none, and a member with no tag stands with no
// parentheses, so it must not compile; an entry of two parts must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id));
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 3741));
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
