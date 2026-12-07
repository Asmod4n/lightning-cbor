// Every struct that cbor::schema meets names a tag. A struct with no tag must not compile there; the same struct
// with a tag must.
#include <cbor/schema.hpp>

#include <vector>

struct record {
    std::uint32_t id;
};
#ifndef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 1703);
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
