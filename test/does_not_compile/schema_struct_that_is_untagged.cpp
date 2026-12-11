// cbor::schema shares the tag of each struct in its handshake and reads every struct behind its tag. A class that
// is a map with no tag has nothing to share, so cbor::schema must not compile for it; the same class with a tag
// must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

class record
{
  public:
    std::uint32_t id = 0;
    record() {}
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::untagged, id);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 3709, id);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::schema::encode(encoded, record{});
}
