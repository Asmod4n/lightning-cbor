// A description exists to give a class its tag number, so a description written by hand that names none, or
// names it `tag` as the old library did, must not compile. A struct with no description and no tag is a plain map.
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
    static constexpr std::uint64_t tag{2001};
#else
    static constexpr std::uint64_t tag_number{2001};
#endif
    static constexpr std::tuple pointers{&record::own};
    static constexpr std::array<std::string_view, 1> names{"own"};
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
