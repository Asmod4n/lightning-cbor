// A sum of two mpz_class is an expression of GMP that views its two numbers, and no mpz_class. The library
// writes the number that the user made of it, so the expression itself must not compile.
#include <cbor/structs.hpp>

#include <cstddef>
#include <vector>

void use(std::vector<std::byte> &out, const mpz_class &a, const mpz_class &b)
{
#ifdef WRONG_USE
    cbor::structs::encode(out, a + b);
#else
    cbor::structs::encode(out, mpz_class{a + b});
#endif
}
