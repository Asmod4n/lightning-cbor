// A class names its tag once. A static member tag and the tag of the description would be two answers to one
// question, so the two together must not compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct record {
#ifdef WRONG_USE
    static constexpr cbor::tag tag{2001};
#endif
    std::uint8_t own = 0;
    record() {}
};
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2002}, own);

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
