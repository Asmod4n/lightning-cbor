// A struct of cbor::schema with a std::string_view member points into the input after decode. A const temporary
// that owns its bytes must not compile as that input; a const std::vector that lives on must.
#include <cbor/schema.hpp>

#include <string_view>
#include <vector>

struct named {
    static constexpr cbor::tag tag{3801};
    std::string_view name;
};

const std::vector<std::byte> bytes_of_a_message();

cbor::decode_result use(named &value, const std::vector<std::byte> &that_lives_on)
{
#ifdef WRONG_USE
    static_cast<void>(that_lives_on);
    return cbor::schema::decode(bytes_of_a_message(), value);
#else
    return cbor::schema::decode(that_lives_on, value);
#endif
}
