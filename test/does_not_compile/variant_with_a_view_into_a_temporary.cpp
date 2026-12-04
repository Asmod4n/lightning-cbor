// A view in an alternative of a std::variant points into the input. A temporary that owns its bytes must not
// compile as that input; an alternative that copies must.
#include <cbor/structs.hpp>

#include <string>
#include <string_view>
#include <variant>
#include <vector>

struct named {
    static constexpr cbor::tag tag{3201};
#ifdef WRONG_USE
    std::string_view name;
#else
    std::string name;
#endif
};

std::vector<char> make_bytes();

std::size_t use()
{
    std::variant<named> value;
    auto r = cbor::structs::decode(make_bytes(), value);
    return r ? std::get<named>(value).name.size() : 0;
}
