// decode fills each described member, and a const member cannot be filled.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
#ifdef WRONG_USE
    const std::uint8_t own = 0;
#else
    std::uint8_t own = 0;
#endif
    record() {}
};
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
