// A character type is a text of one character in cbor::structs. cbor::schema has no form for it, so a struct
// with a character must not compile there; one with a number must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    char32_t letter;
#else
    std::uint32_t letter;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
