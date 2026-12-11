// A struct that holds itself is no view for the library, so the overload that refuses a temporary does not guard
// it. The read must still be refused with the message of a struct that holds itself; a struct with a view that
// does not hold itself must compile from bytes that live.
#include <cbor/structs.hpp>

#include <string_view>
#include <vector>

struct node {
    std::string_view name;
#ifdef WRONG_USE
    std::vector<node> children;
#else
    std::vector<std::string_view> children;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(node, 2001);

#ifdef WRONG_USE
cbor::decode_result use(node &value)
{
    return cbor::structs::decode(std::vector<std::byte>{}, value);
}
#else
cbor::decode_result use(const std::vector<std::byte> &encoded, node &value)
{
    return cbor::structs::decode(encoded, value);
}
#endif
