// The member of a struct that is a std::optional is a key that is absent or present. A std::optional of a
// std::optional would need a third state, so it does not compile as a member.
#include <cbor/structs.hpp>

#include <cstdint>
#include <optional>
#include <vector>

struct record {
    std::uint8_t always;
#ifdef WRONG_USE
    std::optional<std::optional<std::uint8_t>> sometimes;
#else
    std::optional<std::uint8_t> sometimes;
#endif
};

bool use(std::vector<std::byte> &out, record &value)
{
    cbor::structs::encode(out, value);
    auto r = cbor::structs::decode(out, value);
    return static_cast<bool>(r);
}
