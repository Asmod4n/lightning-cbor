// A base class can be private or stand twice, and one build would read through it where the other does not. So
// the list names members of the class itself only.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

struct base {
    std::uint8_t of_the_base = 0;
};
struct record : base {
    std::uint8_t own = 0;
#ifdef WRONG_USE
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own, of_the_base)
#else
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)
#endif
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
