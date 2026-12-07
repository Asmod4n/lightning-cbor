// A std::array has a count of elements that the compiler knows. A path with an index outside of it must not
// compile; the same path with the index of the last element must.
#include <cbor/schema.hpp>

#include <array>
#include <vector>

struct record {
    std::array<std::uint16_t, 3> numbers;
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

bool use(const std::vector<std::byte> &encoded, std::uint16_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<record, "$.numbers[3]">(encoded, value);
#else
    auto r = cbor::schema::at_path<record, "$.numbers[2]">(encoded, value);
#endif
    return !r;
}
