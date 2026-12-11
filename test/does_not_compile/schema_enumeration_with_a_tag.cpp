// cbor::schema writes each member at a fixed place, and it does not read a tag before a member that is an
// enumeration. An enumeration with a tag must not compile there, so that the tag is never lost on the wire. The
// same enumeration with no tag must compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

enum class colour : std::uint8_t { red = 1, green = 2 };
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(colour, 3603);
#endif

struct record {
    colour fill = colour::red;
};
CBOR_DEFINE_TYPE(record, 3604);

void use(std::vector<std::byte> &encoded)
{
    cbor::schema::encode(encoded, record{});
}
