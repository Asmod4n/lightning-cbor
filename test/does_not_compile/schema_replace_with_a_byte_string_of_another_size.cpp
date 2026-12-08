// replace_at_path overwrites a member where it stands, so the new value has the size of the old one. A
// std::array<std::byte, 9> for a member of std::array<std::byte, 8> must not compile; one of 8 bytes must.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <vector>

struct key_holder {
    std::array<std::byte, 8> key;
};
CBOR_DEFINE_TYPE_MEMBERS(key_holder, 3401);

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<key_holder, "$.key">(encoded, std::array<std::byte, 9>{});
#else
    return cbor::schema::replace_at_path<key_holder, "$.key">(encoded, std::array<std::byte, 8>{});
#endif
}
