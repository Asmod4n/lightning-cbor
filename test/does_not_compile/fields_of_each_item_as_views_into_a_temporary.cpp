// A parameter that is a view points into the input during the call. A temporary that owns its bytes is refused
// as that input, as for the form with one path; the same call with copies compiles.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#ifdef WRONG_USE
using text_parameter = std::string_view;
#else
using text_parameter = const std::string &;
#endif

std::vector<char> make_bytes();

bool use(std::uint64_t &sum)
{
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(
        make_bytes(), [&](text_parameter text, std::uint32_t likes) { sum += text.size() + likes; });
    return static_cast<bool>(r);
}
