// A wildcard names several items, and a value holds one. Among several paths a wildcard does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::uint64_t &id, std::string &text)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.id", "$.tags[*]">(bytes, id, text);
#else
    auto r = cbor::structs::at_path<"$.id", "$.tags[0]">(bytes, id, text);
#endif
    return static_cast<bool>(r);
}
