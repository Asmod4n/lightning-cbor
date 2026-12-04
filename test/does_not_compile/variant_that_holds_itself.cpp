// A struct that holds itself is not read, because its depth has no bound. That holds for a struct that holds
// itself through a std::variant in a std::vector too; a variant whose alternatives hold no variant must compile.
#include <cbor/structs.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct leaf {
    static constexpr cbor::tag tag{3201};
    std::int64_t number;
};
struct node;
#ifdef WRONG_USE
using child = std::variant<leaf, node>;
#else
using child = std::variant<leaf>;
#endif
struct node {
    static constexpr cbor::tag tag{3202};
    std::vector<child> children;
};

cbor::decode_result use(const std::vector<std::byte> &encoded, node &value)
{
    return cbor::structs::decode(encoded, value);
}
