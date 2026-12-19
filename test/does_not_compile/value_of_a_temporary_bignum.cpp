// The value of a bignum can hold a span into the bytes of the input, and the alternatives live in the bignum. A
// reference to the value of a temporary bignum would outlive the bignum. The value of a named bignum must compile.
#include <cbor/structs.hpp>

#include <variant>

cbor::bignum make_bignum();

std::size_t use()
{
#ifdef WRONG_USE
    const auto &held = make_bignum().value();
    return held.index();
#else
    const cbor::bignum named = make_bignum();
    return named.value().index();
#endif
}
