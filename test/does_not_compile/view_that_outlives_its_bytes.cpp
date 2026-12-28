// Only clang checks this one: a view that is used after the scope of its named buffer. The good use keeps
// the buffer in the scope of the view.
#include <cbor/structs.hpp>

std::vector<char> make_bytes();

std::size_t use()
{
    std::string_view text;
#ifdef WRONG_USE
    {
        const std::vector<char> encoded = make_bytes();
        auto r = cbor::structs::decode(encoded, text);
        if (!r)
            return 0;
    }
#else
    const std::vector<char> encoded = make_bytes();
    auto r = cbor::structs::decode(encoded, text);
    if (!r)
        return 0;
#endif
    return text.size();
}
