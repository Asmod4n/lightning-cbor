// The other headers do without <chrono>, so that a program with no time compiles faster. A time in a program
// that misses cbor/chrono.hpp must not compile, and the message must name the header; with the header it must
// compile.
#ifndef WRONG_USE
#include <cbor/chrono.hpp>
#endif
#include <cbor/structs.hpp>

#include <chrono>
#include <vector>

void use(std::vector<std::byte> &encoded, const std::chrono::sys_seconds &value)
{
    cbor::structs::encode(encoded, value);
}
