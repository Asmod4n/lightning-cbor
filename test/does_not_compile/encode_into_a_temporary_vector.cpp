// The bytes appended to a temporary std::vector end with the call, and nobody can read them. Such an encode is a
// wrong use, so it must not compile.
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

void use(std::vector<std::byte> &kept, std::uint32_t value)
{
#ifdef WRONG_USE
    static_cast<void>(kept);
    cbor::structs::encode(std::vector<std::byte>{}, value);
#else
    cbor::structs::encode(kept, value);
#endif
}
