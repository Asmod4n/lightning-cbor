// replace_at_path overwrites a member whose size is fixed, so that no other byte moves. A text must not compile
// as that member; a number beside it must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <string>
#include <vector>

struct named {
    static constexpr cbor::tag tag{3401};
    std::string name;
    std::uint32_t number;
};

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<named, "$.name">(encoded, std::string{"x"});
#else
    return cbor::schema::replace_at_path<named, "$.number">(encoded, std::uint32_t{1});
#endif
}
