// A std::array of numbers is one typed array on the wire, and replace_at_path overwrites whole members, so a path
// to one number of it must not compile; the whole std::array as the member must.
#include <cbor/schema.hpp>

#include <array>
#include <cstdint>
#include <vector>

struct row {
    std::array<std::uint16_t, 3> numbers;
};
CBOR_DEFINE_TYPE_MEMBERS(row, 3401);

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<row, "$.numbers[1]">(encoded, std::uint16_t{1});
#else
    return cbor::schema::replace_at_path<row, "$.numbers">(encoded, std::array<std::uint16_t, 3>{1, 2, 3});
#endif
}
