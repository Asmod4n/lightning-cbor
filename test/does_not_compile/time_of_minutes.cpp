// RFC 9581 has keys for a fraction of a second in steps of a thousand, so a point in time in milliseconds,
// microseconds or nanoseconds is an extended time. A point in time in minutes must not compile; one in
// milliseconds must.
#include <cbor/structs.hpp>

#include <chrono>
#include <vector>

void use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::chrono::sys_time<std::chrono::minutes>{});
#else
    cbor::structs::encode(encoded, std::chrono::sys_time<std::chrono::milliseconds>{});
#endif
}
