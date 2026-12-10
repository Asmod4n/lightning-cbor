// The head of an item selects the alternative of a std::variant. A std::uint8_t and a std::uint32_t both take a
// small value of major type 0, so no head tells them apart, and the variant must not compile. An unsigned and a
// signed integer must compile: major type 0 and major type 1 tell them apart.
#include <cbor/structs.hpp>

#include <cstdint>
#include <variant>
#include <vector>

#ifdef WRONG_USE
using choice = std::variant<std::uint8_t, std::uint32_t>;
#else
using choice = std::variant<std::uint8_t, std::int32_t>;
#endif

bool use(const std::vector<std::byte> &encoded, choice &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
