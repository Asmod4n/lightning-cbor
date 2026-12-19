// A std::span is a view, so a view over a temporary passes the deleted overloads of a temporary. A value of one
// of several paths then points into memory that ends with the call. clang sees it through the capture of
// `encoded` by the values, and the same call with copies must compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <span>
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
    auto r = cbor::structs::at_path<"$.id", "$.text">(std::span<const char>{make_bytes()}, id, body);
    return r && id != 0;
}
