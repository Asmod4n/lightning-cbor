// A std::array has a count of elements that the compiler knows. A path with an index outside of it must not
// compile; the same path with the index of the last element must.
#include <cbor/schema.hpp>

#include <array>
#include <vector>

struct record {
    std::array<std::uint16_t, 3> numbers;
};
CBOR_DEFINE_TYPE(record, 2001);

bool use(const std::vector<std::byte> &encoded, std::uint16_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<"$.numbers[3]", record>(encoded, value);
#else
    auto r = cbor::schema::at_path<"$.numbers[2]", record>(encoded, value);
#endif
    return !r;
}
