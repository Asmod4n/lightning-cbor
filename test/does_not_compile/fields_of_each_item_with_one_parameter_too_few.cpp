// The function gets one item for each further path. A function with fewer parameters has no place for one of
// them, so the call does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::uint64_t &sum)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(bytes, [&](const std::string &text) { sum += text.size(); });
#else
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(
        bytes, [&](const std::string &text, std::uint32_t likes) { sum += text.size() + likes; });
#endif
    return static_cast<bool>(r);
}
