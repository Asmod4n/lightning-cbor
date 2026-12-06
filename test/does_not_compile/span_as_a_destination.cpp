// A std::span of numbers is written as a typed array. It cannot be read into: the bytes of a typed array are
// not aligned and may have the other byte order, so a view of them is no span of numbers. The member must not
// compile as a destination, also inside a struct; a std::vector of the same numbers must.
#include <cbor/structs.hpp>

#include <span>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::span<const double> numbers;
#else
    std::vector<double> numbers;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
