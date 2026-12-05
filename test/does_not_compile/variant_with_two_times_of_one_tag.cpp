// The tag selects the alternative of a std::variant, and every extended time has tag 1001. Two points in time of
// different units in one variant must not compile; a point in time beside a duration must.
#include <cbor/structs.hpp>

#include <chrono>
#include <variant>
#include <vector>

void use(std::vector<std::byte> &encoded)
{
    using std::chrono::sys_time, std::chrono::milliseconds, std::chrono::nanoseconds;
#ifdef WRONG_USE
    cbor::structs::encode(encoded, std::variant<sys_time<milliseconds>, sys_time<nanoseconds>>{});
#else
    cbor::structs::encode(encoded, std::variant<sys_time<milliseconds>, nanoseconds>{});
#endif
}
