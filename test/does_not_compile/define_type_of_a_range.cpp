// A std::vector is an array on the wire, and the library reads it as a range and never as a map of members. A
// tag on it is the work of cbor::tagged_item, so CBOR_DEFINE_TYPE must not compile for a range.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
using numbers = std::vector<std::uint32_t>;
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(numbers, 3602);
#else
CBOR_DEFINE_TYPE(record, 3602);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, numbers{1, 2});
}
