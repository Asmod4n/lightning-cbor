// A view in a std::optional points into the input. A temporary that owns its bytes must not compile as that
// input. The same optional with a copy must.
#include <cbor/structs.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif

std::vector<char> make_bytes();

bool use()
{
    std::optional<text> value{};
    auto r = cbor::structs::decode(make_bytes(), value);
    return r && value.has_value();
}
