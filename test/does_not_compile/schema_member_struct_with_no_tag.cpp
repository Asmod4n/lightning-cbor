// Every struct that cbor::schema meets names a tag, also a struct that is a member of another one. An inner
// struct with no tag must not compile; with a tag it must.
#include <cbor/schema.hpp>

#include <vector>

struct inner {
    std::uint32_t id;
};
struct outer {
    inner one;
};
#ifndef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(inner, 1704);
#endif
CBOR_DEFINE_TYPE_MEMBERS(outer, 1703);

bool use(const std::vector<std::byte> &encoded, outer &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
