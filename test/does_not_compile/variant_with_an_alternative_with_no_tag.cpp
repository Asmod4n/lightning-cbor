// The tag selects the alternative of a std::variant in cbor::structs. An alternative that names no tag must not
// compile; the same struct with a tag must.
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
CBOR_DEFINE_TYPE_MEMBERS(first, 3201);
#ifndef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(second, 3202);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, std::variant<first, second>{});
}
