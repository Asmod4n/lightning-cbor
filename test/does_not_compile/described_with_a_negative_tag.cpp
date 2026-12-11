// A tag number is an unsigned integer (RFC 8949, section 3.4). The macro takes the tag as the integer that the
// user writes, so a negative number must not compile, and must not turn into a large unsigned number.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(record, -3708);
#else
CBOR_DEFINE_TYPE(record, 3708);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
