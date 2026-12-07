// cbor::schema writes whole objects in two of its paths and writes the members in the order of their list, so a
// class that lists its members is no type of cbor::schema; the aggregate with the same member is one.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::uint32_t number = 0;
#ifdef WRONG_USE
    CBOR_DEFINE_TYPE_INTRUSIVE(record, number)
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
