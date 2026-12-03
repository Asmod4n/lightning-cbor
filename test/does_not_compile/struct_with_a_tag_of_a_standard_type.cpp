// Tag 1 belongs to a point in time of the standard library, so a struct with tag 1 must not compile in
// cbor::structs; the same struct with a free tag must.
#include <cbor/structs.hpp>

#include <vector>

struct record {
    std::uint32_t id;
};
#ifdef WRONG_USE
template <> inline constexpr cbor::tag cbor::tag_of<record>{1};
#else
template <> inline constexpr cbor::tag cbor::tag_of<record>{1703};
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
