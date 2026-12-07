// A description names data. A pointer to a member function names none.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

struct record {
    std::uint8_t own = 0;
    std::uint8_t twice() const { return own; }
    record() {}
};
#ifdef WRONG_USE
template <> struct cbor::describe_members<record> {
    static constexpr std::uint64_t tag_number{2001};
    static constexpr std::tuple pointers{&record::own, &record::twice};
    static constexpr std::array<std::string_view, 2> names{"own", "twice"};
};
#else
CBOR_DEFINE_TYPE_MEMBERS(record, 2001, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
