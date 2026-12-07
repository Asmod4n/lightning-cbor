// One member under two names would go to the wire twice, and decode would fill it twice.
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
#ifdef WRONG_USE
template <> struct cbor::describe_members<record> {
    static constexpr std::uint64_t tag_number{2001};
    static constexpr std::tuple pointers{&record::own, &record::own};
    static constexpr std::array<std::string_view, 2> names{"one", "other"};
};
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 2001, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
