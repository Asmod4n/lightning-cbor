// An encode into a fixed destination gives the error output_too_small as a value, so a call whose result nobody
// takes must not compile. An encode into a std::vector gives every error as an exception, and its result may be
// left.
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

bool use(std::array<std::byte, 9> &destination, std::vector<std::byte> &grown, std::uint32_t value)
{
    cbor::structs::encode(grown, value);
#ifdef WRONG_USE
    cbor::structs::encode(std::span{destination}, value);
    return true;
#else
    auto r = cbor::structs::encode(std::span{destination}, value);
    return !r;
#endif
}
