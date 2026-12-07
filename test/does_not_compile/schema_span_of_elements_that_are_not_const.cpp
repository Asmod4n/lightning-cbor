// A std::span is only written, so the library takes a span of const elements. A span of elements that the
// library could change must not compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <span>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::span<double> numbers;
#else
    std::span<const double> numbers;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
