// The type of an element of a std::tuple follows from its index, so the index is written in the path. A pair
// of braces in its place must not compile; a written index must.
#include <cbor/schema.hpp>

#include <string>
#include <tuple>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::tuple<std::uint16_t, std::uint16_t> both;
    std::string text;
};

bool use(const std::vector<std::byte> &encoded, std::uint16_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<record, "$.both[{}]">(encoded, value, 1);
#else
    auto r = cbor::schema::at_path<record, "$.both[1]">(encoded, value);
#endif
    return !r;
}
