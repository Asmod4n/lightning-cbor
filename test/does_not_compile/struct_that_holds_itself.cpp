// A struct that holds itself has no bound of depth that the compiler knows, so a read of it would go as
// deep as the input says. Until such a read has a bound, the type must not compile.
#include <cbor/structs.hpp>

struct node {
    std::string name;
#ifdef WRONG_USE
    std::vector<node> children;
#else
    std::vector<std::string> children;
#endif
};
CBOR_DEFINE_TYPE_MEMBERS(node, 2001);

bool use(const std::vector<std::byte> &encoded, node &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
