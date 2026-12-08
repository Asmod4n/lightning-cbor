// A byte string of fixed size is a std::array<std::byte, N>; a std::span of a fixed extent is no data item
// (owner, 2026-12-08). Writing a std::span<const std::byte, 4> must not compile; a std::span<const std::byte> must.
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

void use(std::vector<std::byte> &encoded, const std::array<std::byte, 4> &key)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::span<const std::byte, 4>{key});
#else
    cbor::structs::encode(encoded, std::span<const std::byte>{key});
#endif
}
