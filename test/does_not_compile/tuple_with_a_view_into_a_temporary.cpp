// A view in a tuple points into the input. A temporary that owns its bytes must not compile as that input, for
// decode and for a path. The same tuple with copies must.
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif

std::vector<char> make_bytes();

bool use()
{
    std::tuple<bool, text> value{};
    auto r = cbor::structs::decode(make_bytes(), value);
    std::pair<text, text> at_the_path{};
    auto p = cbor::structs::at_path<"$[0]">(make_bytes(), at_the_path);
    return r && p && std::get<0>(value);
}
