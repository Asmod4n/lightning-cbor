// cbor::schema refuses a std::vector<bool>, whose elements are no objects. A std::deque<bool> has the same
// form on the wire, so it is refused too, and no peer meets bytes that the vector twin cannot read.
#include <cbor/schema.hpp>

#include <cstdint>
#include <deque>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::deque<bool> flags;
#else
    std::deque<std::uint8_t> flags;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
