// A struct that holds itself is not read, because its depth has no bound. That holds for a struct that holds
// itself through a std::variant in a std::vector too; a variant whose alternatives hold no variant must compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct leaf {
    std::int64_t number;
};
struct node;
CBOR_DEFINE_TYPE_MEMBERS(leaf, 3201);

#ifdef WRONG_USE
using child = std::variant<leaf, node>;
#else
using child = std::variant<leaf>;
#endif
struct node {
    std::vector<child> children;
};
CBOR_DEFINE_TYPE_MEMBERS(node, 3202);

cbor::decode_result use(const std::vector<std::byte> &encoded, node &value)
{
    return cbor::structs::decode(encoded, value);
}
