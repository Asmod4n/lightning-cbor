// A NaN of the peer breaks the order that std::map requires of its keys, and 0.0 and -0.0 are two keys on the
// wire and one key in C++. So a map with a floating-point key must not compile in cbor::structs; the same map
// with an integer key must.
#include <cbor/structs.hpp>

#include <map>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::map<double, std::uint32_t> numbers;
#else
    std::map<std::int64_t, std::uint32_t> numbers;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
