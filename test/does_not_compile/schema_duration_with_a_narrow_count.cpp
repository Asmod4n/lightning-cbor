// RFC 9581 holds the whole seconds in an integer of 64 bits, and cbor::schema writes them in that width. A
// duration with a count of 32 bits could not hold what it reads, so it must not compile; milliseconds must.
#include <cbor/schema.hpp>

#include <chrono>
#include <cstdint>
#include <ratio>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    std::chrono::duration<std::int32_t, std::milli> lap;
#else
    std::chrono::milliseconds lap;
#endif
};

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
