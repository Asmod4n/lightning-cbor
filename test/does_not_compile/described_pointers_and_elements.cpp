// A description lists its members for a map or for an array. With both lists the form on the wire would be
// a guess, so it must not compile; with one list it must.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
    std::uint8_t own = 0;
};
template <> struct cbor::describe_members<record> {
    static constexpr std::uint64_t tag{2001};
    static constexpr std::tuple elements{&record::own};
#ifdef WRONG_USE
    static constexpr std::tuple pointers{&record::own};
#endif
    static constexpr std::array<std::string_view, 1> names{"own"};
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
