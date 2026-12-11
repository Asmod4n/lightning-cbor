// A struct that holds itself is not read, because its depth has no bound. A path reads the item it selects with
// the reads of cbor::structs, so a path into a type that holds itself must be refused with the same message; a
// type that does not hold itself must compile.
#include <cbor/path.hpp>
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

cbor::decode_result use(const std::vector<std::byte> &encoded, child &value)
{
    return cbor::at_path<"$.children[0]">(encoded, value);
}
