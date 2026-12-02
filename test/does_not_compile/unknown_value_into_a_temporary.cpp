// A value of unknown shape that holds views anywhere inside it points into the input, so a temporary that
// owns its bytes must not compile as that input. The same type with copies in the place of views must.
#include <cbor/structs.hpp>

#include <map>
#include <variant>

struct item;
#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif
struct item : std::variant<std::uint64_t, text, std::vector<item>, std::map<text, item>> {
    using variant::variant;
};

std::vector<char> make_bytes();

std::size_t use()
{
    item value;
    auto r = cbor::structs::decode(make_bytes(), value);
    return r ? value.index() : 0;
}
