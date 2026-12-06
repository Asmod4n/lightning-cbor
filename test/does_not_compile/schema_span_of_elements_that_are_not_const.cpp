// A std::span is only written, so the library takes a span of const elements. A span of elements that the
// library could change must not compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <span>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
#ifdef WRONG_USE
    std::span<double> numbers;
#else
    std::span<const double> numbers;
#endif
};

void use(std::vector<std::byte> &out, const record &value)
{
    cbor::schema::encode(out, value);
}
