// A program must not be able to make a cbor::bignum that holds a number: only decode fills one. So a
// cbor::bignum is not built from a number; an empty one is built.
#include <cbor/structs.hpp>

#include <vector>

cbor::bignum use()
{
#ifdef WRONG_USE
    return cbor::bignum{cbor::positive_bignum{5}};
#else
    return cbor::bignum{};
#endif
}
