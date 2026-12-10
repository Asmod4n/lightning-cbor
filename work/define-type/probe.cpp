#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace lib {
template <class E, std::uint64_t N> struct defined : E {
    using E::E;
    constexpr defined() = default;
    constexpr defined(E content) : E(std::move(content)) {}
};
template <class E, std::uint64_t N> constexpr std::type_identity<defined<E, N>> base_of(const defined<E, N> &);
template <class T> concept defined_type = requires(const T &v) { base_of(v); };
}

#define DEFINE(existing, name, number) struct name : ::lib::defined<existing, number> { using ::lib::defined<existing, number>::defined; }

namespace app {
using bytes = std::vector<std::byte>;
using sign1_content = std::tuple<bytes, std::map<std::int64_t, bytes>, std::optional<bytes>, bytes>;
DEFINE(std::string, label, 3602);
DEFINE(sign1_content, sign1, 18);
using sig = std::array<std::byte, 4>;
DEFINE(sig, signature, 3700);
DEFINE(std::vector<std::string>, names, 3701);
}

bool works()
{
    app::label l{"abc"};
    app::label l2(3, 'x');
    app::label l3(std::string{"from a string"});
    app::label l4 = std::string{"converted"};
    bool eq = l == app::label{"abc"} && l != l2 && l3.size() == 13 && l4 == "converted";
    app::sign1 s{app::bytes{}, std::map<std::int64_t, app::bytes>{}, std::nullopt, app::bytes{}};
    app::sign1 s2{app::sign1_content{}};
    std::get<0>(s).push_back(std::byte{1});
    app::signature g{};
    app::signature g2{app::sig{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}}};
    g[0] = std::byte{1};
    app::names n{"a", "b"};
    app::names n2(std::vector<std::string>{"c"});
    return eq && s == s && s2 == s2 && g == g && g2[3] == std::byte{4} && n.size() == 2 && n2.size() == 1;
}
static_assert(lib::defined_type<app::label> && lib::defined_type<app::sign1> && !lib::defined_type<std::string>);
static_assert(sizeof(app::signature) == sizeof(app::sig));

int main() { return works() ? 0 : 1; }
