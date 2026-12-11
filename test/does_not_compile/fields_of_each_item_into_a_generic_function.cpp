// The type of each parameter says as what its item is read. A function whose call operator is a template states
// no type, so the call does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::uint64_t &sum)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(bytes, [&](const auto &text, auto likes) { sum += text.size() + likes; });
#else
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(
        bytes, [&](const std::string &text, std::uint32_t likes) { sum += text.size() + likes; });
#endif
    return static_cast<bool>(r);
}
