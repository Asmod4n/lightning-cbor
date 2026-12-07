// decode fills each listed member, and a const member cannot be filled.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
#ifdef WRONG_USE
    const std::uint8_t own = 0;
#else
    std::uint8_t own = 0;
#endif
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
