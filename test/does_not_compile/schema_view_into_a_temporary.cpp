// A struct of cbor::schema with a view in a member, also inside a std::vector, points into the input. A
// temporary that owns its bytes must not compile as that input, in a full read and in a read of one member.
// The same struct with copies must.
#include <cbor/schema.hpp>

#include <string>
#include <string_view>
#include <vector>

#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif
struct car {
    static constexpr cbor::tag tag{2001};
    std::uint32_t doors;
    std::vector<text> names;
};

std::vector<char> make_bytes();

std::size_t use()
{
    car value{};
    text name;
    auto r = cbor::schema::decode(make_bytes(), value);
    auto t = cbor::schema::unverified_decode(make_bytes(), value);
    auto p = cbor::schema::at_path<car, "$.names[0]">(make_bytes(), name);
    return r && t && p ? value.names.size() + name.size() : 0;
}
