// An extended time of this library is a point in time of the system clock, which is UTC. A point in time of the
// steady clock has no epoch that a peer knows, so it must not compile; one of the system clock must.
#include <cbor/structs.hpp>

#include <chrono>
#include <vector>

void use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::chrono::time_point<std::chrono::steady_clock, std::chrono::milliseconds>{});
#else
    cbor::structs::encode(encoded, std::chrono::time_point<std::chrono::system_clock, std::chrono::milliseconds>{});
#endif
}
