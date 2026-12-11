// A function that takes a view gets a view into the input, and may keep it. A temporary that owns its bytes
// must not compile as that input; a function that takes a copy from the same temporary must.
#include <cbor/path.hpp>

#include <string>
#include <string_view>
#include <vector>

std::vector<char> make_bytes();

std::size_t use()
{
    std::size_t size = 0;
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$[*]">(make_bytes(), [&](std::string_view text) { size += text.size(); });
#else
    auto r = cbor::structs::at_path<"$[*]">(make_bytes(), [&](const std::string &text) { size += text.size(); });
#endif
    return r ? size : 0;
}
