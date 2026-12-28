// A view points into the message. A view that is read into a plain object could outlive the message, so the call
// does not compile, and the message says what to write.
#include <cbor/structs.hpp>

#include <string_view>
#include <vector>

std::size_t use(std::vector<std::byte> message)
{
#ifdef WRONG_USE
    std::string_view text;
    const auto r = cbor::structs::decode(message, text);
    return r ? text.size() : 0;
#else
    cbor::owning<std::string_view> text;
    const auto r = cbor::structs::decode(std::move(message), text);
    return r ? text->size() : 0;
#endif
}
