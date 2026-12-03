// A struct names its tag once. A struct with a static member tag and a tag from outside must not compile; with
// one of them it must.
#include <cbor/structs.hpp>

#include <vector>

struct record {
    static constexpr cbor::tag tag{1703};
    std::uint32_t id;
};
#ifdef WRONG_USE
template <> inline constexpr cbor::tag cbor::tag_of<record>{1703};
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
