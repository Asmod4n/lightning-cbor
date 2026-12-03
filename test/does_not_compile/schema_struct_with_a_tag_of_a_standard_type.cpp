// A struct names its tag with a static member. Tag 1 belongs to a point in time of the standard library, so a
// struct with tag 1 must not compile in cbor::schema; the same struct with a free tag must.
#include <cbor/schema.hpp>

#include <vector>

struct record {
#ifdef WRONG_USE
    static constexpr cbor::tag tag{1};
#else
    static constexpr cbor::tag tag{1703};
#endif
    std::uint32_t id;
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
