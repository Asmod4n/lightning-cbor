// A std::span of elements has no storage of its own, and the bytes of a typed array are not aligned. So
// cbor::schema writes a span and must not read into one; the std::vector twin must compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <span>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::span<const std::uint16_t> numbers;
#else
    std::vector<std::uint16_t> numbers;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
