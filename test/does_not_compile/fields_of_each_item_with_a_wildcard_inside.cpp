// A further path names one item inside each selected item. A wildcard in a further path names several, and one
// parameter holds one, so the call does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::uint64_t &sum)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.tags[*]">(
        bytes, [&](const std::string &text, const std::string &tag) { sum += text.size() + tag.size(); });
#else
    auto r = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.tags[0]">(
        bytes, [&](const std::string &text, const std::string &tag) { sum += text.size() + tag.size(); });
#endif
    return static_cast<bool>(r);
}
