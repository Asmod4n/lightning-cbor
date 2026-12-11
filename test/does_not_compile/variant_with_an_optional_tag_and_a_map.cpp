// A struct with an optional tag is also read with no tag, so it takes the head of a map. A second struct that is
// a map with no tag takes the same head, and no head tells the two apart: the variant must not compile. The same
// structs, each with a tag that must come, must.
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
#ifdef WRONG_USE
CBOR_DEFINE_TYPE(first, cbor::optional_tag{3710});
#else
CBOR_DEFINE_TYPE(first, 3710);
CBOR_DEFINE_TYPE(second, 3711);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, std::variant<first, second>{});
}
