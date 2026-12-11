// The values of a selected item belong to the library and live during the call only. A parameter that is a
// reference to a value that is not const could keep and change them, so the call does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

#ifdef WRONG_USE
using text_parameter = std::string &;
#else
using text_parameter = const std::string &;
#endif

bool use(const std::vector<std::byte> &bytes, std::uint64_t &sum)
{
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(
        bytes, [&](text_parameter text, std::uint32_t likes) { sum += text.size() + likes; });
    return static_cast<bool>(r);
}
