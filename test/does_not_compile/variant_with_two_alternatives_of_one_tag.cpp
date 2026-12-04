// The tag selects the alternative of a std::variant, so two alternatives with one tag number must not compile,
// also where one names it from outside and the other is a tagged item; alternatives with two numbers must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

struct first {
    std::int64_t number;
};
template <> inline constexpr cbor::tag cbor::tag_of<first>{3201};

#ifdef WRONG_USE
using second = cbor::tagged_item<3201, std::string>;
#else
using second = cbor::tagged_item<3202, std::string>;
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, std::variant<first, second>{});
}
