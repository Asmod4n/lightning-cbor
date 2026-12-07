// The place of an element of a std::list depends on the bytes, as that of a std::vector, so a path of replace_at_path through
// a std::list must not compile; a path through a std::array of structs must.
#include <cbor/schema.hpp>

#include <array>
#include <cstdint>
#include <list>
#include <vector>

struct engine {
    std::uint32_t cc;
};
struct car {
    std::list<engine> many;
    std::array<engine, 2> two;
};
CBOR_DEFINE_TYPE_MEMBERS(engine, 3401);
CBOR_DEFINE_TYPE_MEMBERS(car, 3402);

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<car, "$.many[0].cc">(encoded, std::uint32_t{1});
#else
    return cbor::schema::replace_at_path<car, "$.two[0].cc">(encoded, std::uint32_t{1});
#endif
}
