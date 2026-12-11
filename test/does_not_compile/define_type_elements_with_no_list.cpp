// A type with no list of members has one form, CBOR_DEFINE_TYPE. CBOR_DEFINE_TYPE_ELEMENTS with no list would
// give an array of no items, which no struct with members is, so it must not compile; with a list it must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_ELEMENTS(record, 3606);
#else
CBOR_DEFINE_TYPE_ELEMENTS(record, 3606, id);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
