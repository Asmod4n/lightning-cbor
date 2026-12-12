// A const destination cannot take the bytes, so an encode into it must not compile.
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

bool use(std::array<std::byte, 9> &writable, const std::array<std::byte, 9> &read_only, std::uint32_t value)
{
#ifdef WRONG_USE
    auto r = cbor::structs::encode(read_only, value);
#else
    static_cast<void>(read_only);
    auto r = cbor::structs::encode(writable, value);
#endif
    return !r;
}
