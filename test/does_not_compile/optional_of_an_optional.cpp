// A std::optional of a std::optional has two empty states and one null on the wire. It is refused.
#include <cbor/structs.hpp>

#include <cstdint>
#include <optional>
#include <vector>

#ifdef WRONG_USE
using value = std::optional<std::uint8_t>;
#else
using value = std::uint8_t;
#endif

void use(std::vector<std::byte> &out, const std::optional<value> &item)
{
    cbor::structs::encode(out, item);
}
