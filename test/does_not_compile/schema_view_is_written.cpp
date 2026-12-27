// A view reads the elements of a message that another container wrote. It has a range of its own, so a writer
// that took it would give other bytes than the container; the std::vector twin must compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct record {
#ifdef WRONG_USE
    cbor::schema::array_view<std::uint16_t> numbers;
#else
    std::vector<std::uint16_t> numbers;
#endif
};
CBOR_DEFINE_TYPE(record, 2001);

bool use(std::vector<std::byte> &encoded, const record &value)
{
    auto r = cbor::schema::encode(encoded, value);
    return !r;
}
