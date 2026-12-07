// A struct that holds itself has no depth that the compiler knows, and a read of it would go as deep as the
// input asks. The check that refuses such a struct in a std::vector also looks into a tuple.
#include <cbor/structs.hpp>

#include <cstdint>
#include <tuple>
#include <vector>

struct node {
    static constexpr cbor::tag tag{2001};
    std::uint32_t value;
#ifdef WRONG_USE
    std::vector<std::tuple<std::uint32_t, node>> children;
#else
    std::vector<std::tuple<std::uint32_t, std::uint32_t>> children;
#endif
};

bool use(const std::vector<std::byte> &encoded, node &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return static_cast<bool>(r);
}
