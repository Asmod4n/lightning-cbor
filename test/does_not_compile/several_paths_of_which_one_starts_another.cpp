// A path that is the start of another names an item that the other path reads into; one pass reads it once.
#include <cbor/path.hpp>

#include <map>
#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::map<std::string, std::string> &user, std::string &name)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.user", "$.user.name">(bytes, user, name);
#else
    auto r = cbor::structs::at_path<"$.names", "$.user.name">(bytes, user, name);
#endif
    return static_cast<bool>(r);
}
