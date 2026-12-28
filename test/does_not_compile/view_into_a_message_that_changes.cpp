// A view points into the message. A message that is not const could change or go away while the view is used,
// so the call does not compile, and the compiler says what the message must be.
#include <cbor/structs.hpp>

#include <string_view>
#include <vector>

std::vector<std::byte> receive();

std::size_t use()
{
    std::string_view text;
#ifdef WRONG_USE
    std::vector<std::byte> message = receive();
#else
    const std::vector<std::byte> message = receive();
#endif
    const auto r = cbor::structs::decode(message, text);
    return r ? text.size() : 0;
}
