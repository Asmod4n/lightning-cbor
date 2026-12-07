// A struct that holds itself has no bound of depth that the compiler knows, so a read of it would go as deep
// as the input says. cbor::schema must not compile it; the same struct with texts as children must.
#include <cbor/schema.hpp>

#include <string>
#include <vector>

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
    auto r = cbor::schema::decode(encoded, value);
    return !r;
}
