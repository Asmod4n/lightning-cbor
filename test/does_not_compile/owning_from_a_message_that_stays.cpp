// A cbor::owning holds the message itself, so the message moves in. A copy that nobody asked for would cost time.
#include <cbor/structs.hpp>

#include <string_view>
#include <vector>

bool use(std::vector<std::byte> message, cbor::owning<std::string_view> &text)
{
#ifdef WRONG_USE
    const auto r = cbor::structs::decode(message, text);
#else
    const auto r = cbor::structs::decode(std::move(message), text);
#endif
    return static_cast<bool>(r);
}
