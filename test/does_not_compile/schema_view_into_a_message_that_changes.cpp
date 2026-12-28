// The same as view_into_a_message_that_changes.cpp, for cbor::schema. No other header of the library stands
// here, because the check once saw the members of a struct only where another header was included too.
#include <cbor/schema.hpp>

#include <string_view>
#include <vector>

struct lot {
    std::string_view name;
};
template <> struct cbor::describe_members<lot> {
    static constexpr std::uint64_t tag{2600};
};

std::vector<std::byte> receive();

std::size_t use()
{
    lot parked;
#ifdef WRONG_USE
    std::vector<std::byte> message = receive();
#else
    const std::vector<std::byte> message = receive();
#endif
    const auto r = cbor::schema::decode(message, parked);
    return r ? parked.name.size() : 0;
}
