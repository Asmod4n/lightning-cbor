// The bytes written into a temporary std::array end with the call, and nobody can read them. Such an encode is a
// wrong use, so it must not compile.
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

bool use(std::array<std::byte, 9> &kept, std::uint32_t value)
{
#ifdef WRONG_USE
    static_cast<void>(kept);
    auto r = cbor::structs::encode(std::array<std::byte, 9>{}, value);
#else
    auto r = cbor::structs::encode(kept, value);
#endif
    return !r;
}
