// unverified_decode reads a bool with one bit test, which is exact only while cbor::schema writes nothing but
// false and true in the place of a bool. So a struct that holds undefined must not compile in cbor::schema; the
// same struct with null in that place must.
#include <cbor/schema.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

struct call {
    std::uint8_t first;
#ifdef WRONG_USE
    cbor::undefined_t not_given;
#else
    std::nullptr_t not_given;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(call, 2001);

std::size_t use()
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, call{});
    return encoded.size();
}
