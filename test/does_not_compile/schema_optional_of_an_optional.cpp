// An optional stands on the wire as null or as its value. An optional of an optional has two empty states and
// one null, so cbor::schema must not compile it; an optional of a number must.
#include <cbor/schema.hpp>

#include <optional>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::optional<std::optional<std::uint32_t>> number;
#else
    std::optional<std::uint32_t> number;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
