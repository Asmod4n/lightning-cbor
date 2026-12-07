// replace_at_path takes the type of the member exactly, so that no number changes its type on the way. An int for
// a member of std::uint32_t must not compile; a std::uint32_t must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct engine {
    std::uint32_t cc;
};
CBOR_DEFINE_TYPE_MEMBERS(engine, 3401);

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<engine, "$.cc">(encoded, 2000);
#else
    return cbor::schema::replace_at_path<engine, "$.cc">(encoded, std::uint32_t{2000});
#endif
}
