// A struct names its own tag, so a cbor::tagged_item must not hold a struct; it holds a number.
#include <cbor/structs.hpp>

#include <vector>

struct record {
    std::uint32_t id;
};
#ifdef WRONG_USE
using item = cbor::tagged_item<1703, record>;
#else
using item = cbor::tagged_item<1703, std::uint32_t>;
#endif

bool use(const std::vector<std::byte> &encoded, item &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
