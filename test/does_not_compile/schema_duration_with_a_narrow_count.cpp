// RFC 9581 holds the whole seconds in an integer of 64 bits, and cbor::schema writes them in that width. A
// duration with a count of 32 bits could not hold what it reads, so it must not compile; milliseconds must.
#include <cbor/schema.hpp>

#include <chrono>
#include <cstdint>
#include <ratio>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::chrono::duration<std::int32_t, std::milli> lap;
#else
    std::chrono::milliseconds lap;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
