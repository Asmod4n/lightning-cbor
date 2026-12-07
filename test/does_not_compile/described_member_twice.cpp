// A member that stands twice would be two equal keys of one map, which RFC 8949 section 5.6 calls not valid.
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
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own, own);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
