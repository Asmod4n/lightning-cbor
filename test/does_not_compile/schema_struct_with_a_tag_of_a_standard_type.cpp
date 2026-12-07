// A struct names its tag with a static member. Tag 1 belongs to a point in time of the standard library, so a
// struct with tag 1 must not compile in cbor::schema; the same struct with a free tag must.
#include <cbor/schema.hpp>

#include <vector>

struct record {
    std::uint32_t id;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, 1);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 1703);
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
