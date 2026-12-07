// A reference member cannot be set to another object, and no pointer to it exists: the compiler refuses the
// description.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

inline std::uint8_t elsewhere = 0;
struct record {
#ifdef WRONG_USE
    std::uint8_t &own = elsewhere;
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
