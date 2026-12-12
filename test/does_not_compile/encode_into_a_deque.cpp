// An encode writes its bytes in one piece of memory. The bytes of a std::deque stand in several pieces, so an
// encode into it must not compile.
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

void use(std::vector<std::byte> &contiguous, std::deque<std::byte> &pieces, std::uint32_t value)
{
#ifdef WRONG_USE
    static_cast<void>(contiguous);
    static_cast<void>(cbor::structs::encode(pieces, value));
#else
    static_cast<void>(pieces);
    cbor::structs::encode(contiguous, value);
#endif
}
