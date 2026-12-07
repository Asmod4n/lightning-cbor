// A struct with a view in a member, also inside an optional or a nested struct, points into the input. A
// temporary that owns its bytes must not compile as that input. The same struct with copies must.
#include <cbor/structs.hpp>

#include <optional>

#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif
struct engine {
    std::optional<text> fuel;
};
struct car {
    std::uint32_t doors;
    engine motor;
};
CBOR_DEFINE_TYPE_MEMBERS(engine, 2001);
CBOR_DEFINE_TYPE_MEMBERS(car, 2002);

std::vector<char> make_bytes();

std::uint32_t use()
{
    car value{};
    auto r = cbor::structs::decode(make_bytes(), value);
    return r ? value.doors : 0;
}
