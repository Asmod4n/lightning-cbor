// A std::u8string promises UTF-8 to the program, and the library keeps that promise only in a build with
// WITH_UTF8CHECKS. In a build without it, a std::u8string must not compile; in a build with it, it must.
#ifdef WRONG_USE
#undef WITH_UTF8CHECKS
#endif
#include <cbor/structs.hpp>

#include <string>
#include <vector>

struct record {
    std::uint32_t id;
    std::u8string name;
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
