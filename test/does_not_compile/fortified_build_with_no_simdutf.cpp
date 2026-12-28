// Fortify Source is the switch of the C library for more checks, so a program that sets it gets the check of
// UTF-8 too. Where simdutf is missing, the program must hear that the check is not made, so the header warns.
#ifdef WRONG_USE
#undef CBOR_HAS_SIMDUTF
#endif
#include <cbor/structs.hpp>

#include <string>
#include <vector>

void use(std::vector<std::byte> &encoded, const std::u8string &value)
{
    cbor::structs::encode(encoded, value);
}
