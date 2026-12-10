// The head of an item selects the alternative of a std::variant. A vector of numbers is read from a typed array of
// RFC 8746, which has a tag, so it takes the head of a tag beside a tagged struct, and the variant must not
// compile. A vector of texts takes no tag and must compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

struct point {
    std::int64_t x;
    std::int64_t y;
};
CBOR_DEFINE_TYPE_MEMBERS(point, 3301);

#ifdef WRONG_USE
using choice = std::variant<std::vector<std::int32_t>, point>;
#else
using choice = std::variant<std::vector<std::string>, point>;
#endif

bool use(const std::vector<std::byte> &encoded, choice &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
