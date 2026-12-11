// A std::array<std::byte, N> is a byte string, and a byte string has no elements. A path with an index into it
// must not compile; the same path to the whole byte string must.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <vector>

struct signed_message {
    std::array<std::byte, 64> signature;
};
CBOR_DEFINE_TYPE(signed_message, 2001);

bool use(const std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    std::byte value{};
    auto r = cbor::schema::at_path<"$.signature[3]", signed_message>(encoded, value);
#else
    std::array<std::byte, 64> value{};
    auto r = cbor::schema::at_path<"$.signature", signed_message>(encoded, value);
#endif
    return !r;
}
