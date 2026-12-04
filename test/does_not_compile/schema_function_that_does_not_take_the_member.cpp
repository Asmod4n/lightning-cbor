// The function of a walk of cbor::schema takes the member that the path names. A function that takes
// another type must not compile; a function that takes the type of the member must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <string>
#include <vector>

struct row {
    static constexpr cbor::tag tag{2001};
    std::vector<std::uint32_t> numbers;
};

std::size_t use(const std::vector<std::byte> &encoded)
{
    std::size_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<row, "$.numbers[*]">(encoded, [&](const std::string &text) { sum += text.size(); });
#else
    auto r = cbor::schema::at_path<row, "$.numbers[*]">(encoded, [&](std::uint32_t one) { sum += one; });
#endif
    return r ? sum : 0;
}
