// The check of the error is mandatory: a call whose result nobody takes must not compile.
#include <cbor/structs.hpp>

bool use(const std::vector<std::byte> &encoded, std::uint32_t &value)
{
#ifdef WRONG_USE
    cbor::structs::decode(encoded, value);
    return true;
#else
    auto r = cbor::structs::decode(encoded, value);
    return !r;
#endif
}
