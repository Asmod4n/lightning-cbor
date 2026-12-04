// A path of cbor::schema with a wildcard may name several members, so its value is a function that takes each
// of them. One value of the type of a member must not compile there; a function must.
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
    auto r = cbor::schema::at_path<row, "$.numbers[*]">(encoded, [&](std::uint32_t one) { number += one; });
#endif
    return r ? number : 0;
}
