// char and wchar_t have no fixed encoding of their own, so neither is a data item; char32_t is one.
#include <cbor/structs.hpp>

#include <vector>

void use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    cbor::structs::encode(encoded, 'a');
#else
    cbor::structs::encode(encoded, U'a');
#endif
}
