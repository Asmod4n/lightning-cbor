// The type of an element of a std::tuple follows from its index, so the index is written in the path. A pair
// of braces in its place must not compile; a written index must.
#include <cbor/schema.hpp>

#include <string>
#include <tuple>
#include <vector>

struct record {
    std::tuple<std::uint16_t, std::uint16_t> both;
    std::string text;
};
CBOR_DEFINE_TYPE(record, 2001);

bool use(const std::vector<std::byte> &encoded, std::uint16_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<"$.both[{}]", record>(encoded, value, 1);
#else
    auto r = cbor::schema::at_path<"$.both[1]", record>(encoded, value);
#endif
    return !r;
}
