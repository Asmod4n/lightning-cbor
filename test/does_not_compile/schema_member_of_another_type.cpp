// cbor::schema takes only members whose encoded size is known at compile time. A member of another type, here a
// text with no bound, must not compile; the same struct with a number in its place must.
#include <cbor/schema.hpp>

#include <string>

struct record {
    std::uint32_t id;
#ifdef WRONG_USE
    std::string name;
#else
    std::uint16_t name;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
