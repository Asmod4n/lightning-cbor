// Bytes are a byte string, and a byte string is contiguous: a std::vector<std::byte> or a span of bytes. A
// std::list of bytes would be a second form of the same item, so it must not compile.
#include <cbor/schema.hpp>

#include <cstddef>
#include <list>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    std::list<std::byte> bytes;
#else
    std::vector<std::byte> bytes;
#endif
};

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
