// The compiler makes the item, so it must know the value. A variable that a program can change is no such
// value, and it must not compile; the same variable as constexpr must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <string_view>

struct record {
    std::string_view body;
    std::uint16_t info;
};
#ifdef WRONG_USE
record value{"hello world", 16};
#else
constexpr record value{"hello world", 16};
#endif

std::size_t use()
{
    return cbor::structs::encode<value>().size();
}
