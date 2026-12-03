// cbor::tag_of names the tag of a struct or a class. A tag for a std::vector must not compile; a tag for a
// struct must.
#include <cbor/structs.hpp>

#include <vector>

struct record {
    std::uint32_t id;
};
#ifdef WRONG_USE
template <> inline constexpr cbor::tag cbor::tag_of<std::vector<std::uint32_t>>{1703};
#else
template <> inline constexpr cbor::tag cbor::tag_of<record>{1703};
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
