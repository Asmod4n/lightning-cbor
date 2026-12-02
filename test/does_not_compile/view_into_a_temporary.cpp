// A view points into the bytes of the input. A temporary that owns its bytes ends with the call, so the view
// would point at memory that is not alive. A copy from the same temporary is safe and must compile.
#include <cbor/structs.hpp>

std::vector<char> make_bytes();

std::size_t use()
{
#ifdef WRONG_USE
    std::string_view text;
#else
    std::string text;
#endif
    auto r = cbor::structs::decode(make_bytes(), text);
    return r ? text.size() : 0;
}
