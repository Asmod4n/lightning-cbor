// A class that the library reads before its description stands would be read as an aggregate in one place and
// through its description in another. So a description after the first use must not compile.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
    std::uint8_t own;
    std::uint8_t other;
};
#ifdef WRONG_USE
#else
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#else
#endif
