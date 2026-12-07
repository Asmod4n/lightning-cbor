// The macro writes a specialisation of a template of namespace cbor, which the language allows only in a
// namespace that encloses cbor. So the macro stands outside every namespace.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

namespace app
{
struct record {
    std::uint8_t own = 0;
    record() {}
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#endif
}
#ifndef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(app::record, cbor::tag{2001}, own);
#endif
using app::record;

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
