// An index from an argument of the call belongs to the form with one path. Among several paths it does not compile.
#include <cbor/path.hpp>

#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::string &first, std::string &second)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.tags[0]", "$.tags[{}]">(bytes, first, second);
#else
    auto r = cbor::structs::at_path<"$.tags[0]", "$.tags[1]">(bytes, first, second);
#endif
    return static_cast<bool>(r);
}
