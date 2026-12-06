// RFC 9581 has keys for seconds and for fractions of a second in steps of three decimal digits. A time of
// minutes has no key, so it must not compile in cbor::schema; a time of milliseconds must.
#include <cbor/schema.hpp>

#include <chrono>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    std::chrono::sys_time<std::chrono::minutes> at;
#else
    std::chrono::sys_time<std::chrono::milliseconds> at;
#endif
};

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
