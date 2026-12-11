// A wildcard and a slice of a path of cbor::schema stand on a std::vector or a std::array. On a struct they
// must not compile; on the std::vector inside it they must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct row {
    std::vector<std::uint32_t> numbers;
};
struct table {
    row first;
};
CBOR_DEFINE_TYPE(row, 2001);
CBOR_DEFINE_TYPE(table, 2002);

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<"$.first[*]", table>(encoded, [&](std::uint32_t one) { sum += one; });
#else
    auto r = cbor::schema::at_path<"$.first.numbers[*]", table>(encoded, [&](std::uint32_t one) { sum += one; });
#endif
    return r ? sum : 0;
}
