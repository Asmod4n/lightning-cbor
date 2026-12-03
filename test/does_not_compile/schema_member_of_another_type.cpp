// cbor::schema takes a number, a bool, a text, a std::vector of them and a struct of them. A member of another
// type, here a std::vector<bool>, whose elements are no objects of their own, must not compile; the same struct
// with a number in its place must.
#include <cbor/schema.hpp>

#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
#ifdef WRONG_USE
    std::vector<bool> flags;
#else
    std::uint16_t flags;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
