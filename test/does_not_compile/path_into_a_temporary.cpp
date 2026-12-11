// A view that a path fills points into the input, as a view of a decode does. A temporary that owns its
// bytes must not compile as that input; a copy from the same temporary must.
#include <cbor/path.hpp>

std::vector<char> make_bytes();

std::size_t use()
{
#ifdef WRONG_USE
    std::string_view text;
#else
    std::string text;
#endif
    auto r = cbor::structs::at_path<"$.name">(make_bytes(), text);
    return r ? text.size() : 0;
}
