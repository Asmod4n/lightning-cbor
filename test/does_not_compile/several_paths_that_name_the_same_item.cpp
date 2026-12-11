// Two paths that select the same item, also where one writes the name in brackets, would read one item twice.
#include <cbor/path.hpp>

#include <string>
#include <vector>

bool use(const std::vector<std::byte> &bytes, std::string &first, std::string &second)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.user.name", "$['user']['name']">(bytes, first, second);
#else
    auto r = cbor::structs::at_path<"$.user.name", "$['user']['screen_name']">(bytes, first, second);
#endif
    return static_cast<bool>(r);
}
