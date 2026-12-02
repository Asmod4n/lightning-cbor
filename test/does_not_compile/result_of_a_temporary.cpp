// A result must be a named object before it is tested, so that the test of the error cannot hide in an
// expression. The good use and the wrong use differ in this one point.
#include <cbor/structs.hpp>

bool use(const std::vector<std::byte> &encoded, std::uint32_t &value)
{
#ifdef WRONG_USE
    return !cbor::structs::decode(encoded, value);
#else
    auto r = cbor::structs::decode(encoded, value);
    return !r;
#endif
}
