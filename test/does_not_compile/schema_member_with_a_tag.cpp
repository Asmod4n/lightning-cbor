// cbor::schema lays out each member by its type alone, and its handshake knows no tag of a member. A tag that an
// entry gives a member would be lost there with no error, so cbor::schema must not compile for it; the same class
// with no entry must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, (id, 3741));
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3740, id);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::schema::encode(encoded, record{});
}
