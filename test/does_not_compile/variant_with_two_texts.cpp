// The head of an item selects the alternative of a std::variant. A std::string and a std::u8string both take a
// text string, so no head tells them apart, and the variant must not compile. A text beside bytes must compile.
#include <cbor/structs.hpp>

#include <string>
#include <variant>
#include <vector>

#ifdef WRONG_USE
using choice = std::variant<std::string, std::u8string>;
#else
using choice = std::variant<std::string, std::vector<std::byte>>;
#endif

bool use(const std::vector<std::byte> &encoded, choice &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
