// cbor::schema refuses a std::vector<bool>, whose elements are no objects. A std::deque<bool> has the same
// form on the wire, so it is refused too, and no peer meets bytes that the vector twin cannot read.
#include <cbor/schema.hpp>

#include <cstdint>
#include <deque>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    std::deque<bool> flags;
#else
    std::deque<std::uint8_t> flags;
#endif
};

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
