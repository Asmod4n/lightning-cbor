// The head of an item selects the alternative of a std::variant in cbor::structs. Two structs with no tag are
// both a map on the wire, so no head tells them apart, and the variant must not compile; the same structs with a
// tag each must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct first {
    std::int64_t number;
};
struct second {
    std::int64_t number;
};
#ifndef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(first, 3201);
CBOR_DEFINE_TYPE_MEMBERS(second, 3202);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, std::variant<first, second>{});
}
