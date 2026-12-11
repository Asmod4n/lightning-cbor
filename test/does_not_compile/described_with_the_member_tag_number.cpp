// A description names its tag in the member tag, as the macros and the argument of cbor::tagged_item do. A
// description written by hand with the member tag_number must not compile, so that no class keeps a member that
// the library does not read.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
    std::uint8_t own = 0;
    record() {}
};
template <> struct cbor::describe_members<record> {
#ifdef WRONG_USE
    static constexpr std::uint64_t tag_number{2001};
#endif
    static constexpr std::uint64_t tag{2001};
    static constexpr std::tuple pointers{&record::own};
    static constexpr std::array<std::string_view, 1> names{"own"};
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
