// Every struct that cbor::schema meets names a tag, also a struct that is a member of another one. An inner
// struct with no tag must not compile; with a tag it must.
#include <cbor/schema.hpp>

#include <vector>

struct inner {
#ifndef WRONG_USE
    static constexpr cbor::tag tag{1704};
#endif
    std::uint32_t id;
};
struct outer {
    static constexpr cbor::tag tag{1703};
    inner one;
};

bool use(const std::vector<std::byte> &encoded, outer &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
