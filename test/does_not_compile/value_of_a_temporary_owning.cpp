// The value of an owning points into the bytes that the owning holds. A reference to the value of a
// temporary owning would outlive those bytes.
#include <cbor/structs.hpp>

cbor::owning<std::string_view, std::vector<char>> make_owning();

std::size_t use()
{
#ifdef WRONG_USE
    return (*make_owning()).size();
#else
    const auto named = make_owning();
    return (*named).size();
#endif
}
