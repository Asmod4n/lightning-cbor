// A view inside a std::array, a std::optional, a std::variant or a map of a struct of cbor::schema points into
// the input. A temporary that owns its bytes must not compile as that input. The same struct with copies must.
#include <cbor/schema.hpp>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#ifdef WRONG_USE
using text = std::string_view;
#else
using text = std::string;
#endif
struct in_an_array {
    static constexpr cbor::tag tag{2001};
    std::array<text, 2> names;
};
struct in_an_optional {
    static constexpr cbor::tag tag{2002};
    std::optional<text> name;
};
struct in_a_variant {
    static constexpr cbor::tag tag{2003};
    std::variant<std::uint8_t, text> name;
};
struct in_a_map {
    static constexpr cbor::tag tag{2004};
    std::map<std::uint8_t, text> names;
};

std::vector<char> make_bytes();

bool use()
{
    in_an_array first{};
    in_an_optional second{};
    in_a_variant third{};
    in_a_map fourth{};
#if !defined(WRONG_USE) || WRONG_USE == 1
    auto a = cbor::schema::decode(make_bytes(), first);
#else
    auto a = cbor::schema::unverified_decode(make_bytes(), first);
#endif
    auto b = cbor::schema::decode(make_bytes(), second);
    auto c = cbor::schema::decode(make_bytes(), third);
    auto d = cbor::schema::decode(make_bytes(), fourth);
    return a && b && c && d;
}
