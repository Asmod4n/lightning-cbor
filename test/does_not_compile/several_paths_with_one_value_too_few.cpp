// Each path fills one value. A call with fewer values than paths has no value for a path and does not compile.
#include <cbor/path.hpp>

#include <cstdint>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::uint64_t &id, std::string &text)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.id", "$.text", "$.lang">(bytes, id, text);
#else
    auto r = cbor::structs::at_path<"$.id", "$.text">(bytes, id, text);
#endif
    return static_cast<bool>(r);
}
