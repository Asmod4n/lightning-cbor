// A value that is a view points into the input. A temporary that owns its bytes must not compile as that input
// where one of several values is a view. The same call with copies must.
#include <cbor/path.hpp>

#include <cstdint>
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
    std::uint64_t id = 0;
    text body{};
    auto r = cbor::structs::at_path<"$.id", "$.text">(make_bytes(), id, body);
    return r && id != 0;
}
