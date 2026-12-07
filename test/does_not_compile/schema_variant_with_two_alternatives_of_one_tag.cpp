// In cbor::schema the tag selects the alternative of a std::variant of structs, so two alternatives with one
// tag number must not compile; alternatives with two numbers must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct first {
    std::uint32_t number;
};
struct second {
    std::uint32_t number;
};
struct holder {
    std::variant<first, second> either;
};
CBOR_DEFINE_TYPE_MEMBERS(first, 3201);
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(second, 3201);
#else
CBOR_DEFINE_TYPE_MEMBERS(second, 3202);
#endif
CBOR_DEFINE_TYPE_MEMBERS(holder, 3203);

cbor::decode_result use(const std::vector<std::byte> &encoded, holder &value)
{
    return cbor::schema::decode(encoded, value);
}
