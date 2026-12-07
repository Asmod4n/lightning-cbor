// A description written by hand has one name for each pointer.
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
    static constexpr std::uint64_t tag_number{2001};
    static constexpr std::tuple pointers{&record::own};
#ifdef WRONG_USE
    static constexpr std::array<std::string_view, 2> names{"own", "other"};
#else
    static constexpr std::array<std::string_view, 1> names{"own"};
#endif
};

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
