// A NaN of the peer breaks the order that std::set requires of its elements, and 0.0 and -0.0 are two elements
// on the wire and one in C++. So a set of floating-point numbers must not compile; a set of integers must.
#include <cbor/structs.hpp>

#include <set>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::set<double> numbers;
#else
    std::set<std::int64_t> numbers;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
