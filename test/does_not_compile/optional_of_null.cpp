// A std::optional of std::nullptr_t would read null in two ways: as empty and as its value. It is refused.
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#ifdef WRONG_USE
using value = std::nullptr_t;
#else
using value = std::uint8_t;
#endif

void use(std::vector<std::byte> &out, const std::optional<value> &item)
{
    cbor::structs::encode(out, item);
}
