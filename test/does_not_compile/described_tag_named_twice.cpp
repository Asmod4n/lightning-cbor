// A class names its tag once. A static member tag and a tag in the description would be two answers to one
// question, so the two together must not compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::uint8_t own = 0;
    record() {}
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2002}, own);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::untagged, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
