// cbor::schema does not read a wildcard selector yet, so such a path must not compile there and must not be
// read as an index; the same path with an index must compile.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct row {
    static constexpr cbor::tag tag{2001};
    std::vector<std::uint32_t> numbers;
};

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t number = 0;
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<row, "$.numbers[*]">(encoded, number);
#else
    auto r = cbor::schema::at_path<row, "$.numbers[0]">(encoded, number);
#endif
    return r ? number : 0;
}
