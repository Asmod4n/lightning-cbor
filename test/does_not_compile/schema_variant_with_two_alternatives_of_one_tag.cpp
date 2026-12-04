// In cbor::schema the tag selects the alternative of a std::variant of structs, so two alternatives with one
// tag number must not compile; alternatives with two numbers must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <variant>
#include <vector>

struct first {
    static constexpr cbor::tag tag{3201};
    std::uint32_t number;
};
struct second {
#ifdef WRONG_USE
    static constexpr cbor::tag tag{3201};
#else
    static constexpr cbor::tag tag{3202};
#endif
    std::uint32_t number;
};
struct holder {
    static constexpr cbor::tag tag{3203};
    std::variant<first, second> either;
};

cbor::decode_result use(const std::vector<std::byte> &encoded, holder &value)
{
    return cbor::schema::decode(encoded, value);
}
