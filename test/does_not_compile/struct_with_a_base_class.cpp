// The members of a base class are not read, so a struct with a base class must not compile; the same members
// in one struct must.
#include <cbor/structs.hpp>

#include <vector>

struct base {
    std::uint32_t id;
};
#ifdef WRONG_USE
struct record : base {
    std::uint32_t more;
};
#else
struct record {
    std::uint32_t id;
    std::uint32_t more;
};
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
