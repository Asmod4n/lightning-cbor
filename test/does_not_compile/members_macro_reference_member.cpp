// A reference member cannot be set to another object, so decode cannot fill one. With reflection the library
// says so; without, the compiler refuses the pointer to the member.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

inline std::uint8_t elsewhere = 0;
struct record {
#ifdef WRONG_USE
    std::uint8_t &own = elsewhere;
#else
    std::uint8_t own = 0;
#endif
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
