// CBOR_DEFINE_TYPE names a tag alone, and the library finds the members of an aggregate by itself. A class
// with a constructor is no aggregate, so the library cannot find its members: it must name them with
// CBOR_DEFINE_TYPE_MEMBERS, and CBOR_DEFINE_TYPE must not compile for it.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
#ifdef WRONG_USE
    record() {}
#endif
};
CBOR_DEFINE_TYPE(record, 3601);

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
