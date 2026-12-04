// The tag selects the alternative of a std::variant in cbor::structs. An alternative that names no tag must not
// compile; the same struct with a tag must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct first {
    static constexpr cbor::tag tag{3201};
    std::int64_t number;
};
struct second {
#ifndef WRONG_USE
    static constexpr cbor::tag tag{3202};
#endif
    std::int64_t number;
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, std::variant<first, second>{});
}
