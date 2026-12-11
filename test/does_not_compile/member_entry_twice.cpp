// A member stands once in the list, with a tag or with none. Twice it would give two keys or two elements for one
// value, so it must not compile; once it must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    std::uint32_t id = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_ELEMENTS(record, 3740, (id, 3741), id);
#else
CBOR_DEFINE_TYPE_ELEMENTS(record, 3740, (id, 3741));
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
