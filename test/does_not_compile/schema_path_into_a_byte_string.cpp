// A std::array<std::byte, N> is a byte string, and a byte string has no elements. A path with an index into it
// must not compile; the same path to the whole byte string must.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <vector>

struct signed_message {
    std::array<std::byte, 64> signature;
};
CBOR_DEFINE_TYPE_MEMBERS(signed_message, 2001);

bool use(const std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    std::byte value{};
    auto r = cbor::schema::at_path<signed_message, "$.signature[3]">(encoded, value);
#else
    std::array<std::byte, 64> value{};
    auto r = cbor::schema::at_path<signed_message, "$.signature">(encoded, value);
#endif
    return !r;
}
