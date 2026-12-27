// The bytes of a temporary end with the call, and a view into them would stay. The view stands behind a
// std::vector and a std::tuple, where the library must see it too.
#include <cbor/schema.hpp>

#include <cstdint>
#include <tuple>
#include <vector>

struct record {
    std::vector<std::tuple<int, cbor::schema::array_view<std::uint16_t>>> numbers;
};
CBOR_DEFINE_TYPE(record, 2001);

std::vector<std::byte> make_bytes();

std::size_t use()
{
    const std::vector<std::byte> encoded = make_bytes();
    record value;
#ifdef WRONG_USE
    auto r = cbor::schema::decode(make_bytes(), value);
#else
    auto r = cbor::schema::decode(encoded, value);
#endif
    return !r ? encoded.size() : value.numbers.size();
}
