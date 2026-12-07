// With no list of members the library finds the members itself, which it can do for an aggregate only. A class
// with a constructor is no aggregate, so its description must list its members.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint8_t own = 0;
#ifdef WRONG_USE
    record() {}
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
