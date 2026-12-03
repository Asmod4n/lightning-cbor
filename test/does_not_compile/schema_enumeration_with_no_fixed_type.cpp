// An enumeration with no fixed underlying type has only the values that its enumerators span, and another
// value is undefined behaviour. A number of the peer could be such a value, so cbor::schema must not compile
// that enumeration; the same enumeration with a fixed underlying type must.
#include <cbor/schema.hpp>

#include <vector>

#ifdef WRONG_USE
enum color { red, green };
#else
enum color : std::uint8_t { red, green };
#endif
struct record {
    static constexpr cbor::tag tag{2001};
    color paint;
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
