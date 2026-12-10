// The head of an item selects the alternative of a std::variant. A float and a double both take every float of
// major type 7, so no head tells them apart, and the variant must not compile. A float beside a bool must compile.
#include <cbor/structs.hpp>

#include <variant>
#include <vector>

#ifdef WRONG_USE
using choice = std::variant<float, double>;
#else
using choice = std::variant<double, bool>;
#endif

bool use(const std::vector<std::byte> &encoded, choice &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
