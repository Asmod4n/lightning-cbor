// A std::span of bytes as a member of a struct of cbor::schema points into the input. A temporary that owns
// its bytes must not compile as that input. The same struct with a copy of the bytes must.
#include <cbor/schema.hpp>

#include <span>
#include <vector>

#ifdef WRONG_USE
using bytes = std::span<const std::byte>;
#else
using bytes = std::vector<std::byte>;
#endif
struct record {
    std::uint32_t id;
    bytes key;
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

std::vector<std::byte> make_bytes();

std::size_t use()
{
    record value{};
    auto r = cbor::schema::decode(make_bytes(), value);
    return r ? value.key.size() : 0;
}
