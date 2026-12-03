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
    static constexpr cbor::tag tag{2001};
    std::optional<text> fuel;
};
struct car {
    static constexpr cbor::tag tag{2002};
    std::uint32_t doors;
    engine motor;
};

std::vector<char> make_bytes();

std::uint32_t use()
{
    car value{};
    auto r = cbor::structs::decode(make_bytes(), value);
    return r ? value.doors : 0;
}
