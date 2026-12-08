// A path reads a member as the type that the struct states. A std::array<std::byte, 8> read as a std::span of
// bytes, or as a std::array of another size, must not compile; read as itself it must.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

struct key_holder {
    std::array<std::byte, 8> key;
};
CBOR_DEFINE_TYPE_MEMBERS(key_holder, 2001);

bool use(const std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    std::span<const std::byte> viewed;
    std::array<std::byte, 9> longer{};
    auto r = cbor::schema::at_path<key_holder, "$.key">(encoded, viewed);
    auto s = cbor::schema::at_path<key_holder, "$.key">(encoded, longer);
#else
    std::array<std::byte, 8> viewed{};
    std::array<std::byte, 8> longer{};
    auto r = cbor::schema::at_path<key_holder, "$.key">(encoded, viewed);
    auto s = cbor::schema::at_path<key_holder, "$.key">(encoded, longer);
#endif
    return !r && !s;
}
