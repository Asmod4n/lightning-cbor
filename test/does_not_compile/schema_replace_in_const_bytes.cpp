// replace_at_path writes into the bytes that it takes. Bytes that are const must not compile as its
// destination; the same bytes that are not const must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct engine {
    std::uint32_t cc;
};
CBOR_DEFINE_TYPE_MEMBERS(engine, 3401);

#ifdef WRONG_USE
cbor::decode_result use(const std::vector<std::byte> &encoded)
#else
cbor::decode_result use(std::vector<std::byte> &encoded)
#endif
{
    return cbor::schema::replace_at_path<engine, "$.cc">(encoded, std::uint32_t{1});
}
