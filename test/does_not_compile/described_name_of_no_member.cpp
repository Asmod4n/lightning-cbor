// A name in the list that names no member is a mistake of the user, and it must not compile.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
    std::uint8_t own = 0;
    record() {}
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own, other);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
