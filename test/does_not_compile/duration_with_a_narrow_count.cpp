// A duration of this library is one of the four durations of the standard library from seconds to nanoseconds,
// whose count has 64 bits. A duration with a count of 32 bits must not compile; std::chrono::milliseconds must.
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <ratio>
#include <vector>

void use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::chrono::duration<std::int32_t, std::milli>{});
#else
    cbor::structs::encode(encoded, std::chrono::milliseconds{});
#endif
}
