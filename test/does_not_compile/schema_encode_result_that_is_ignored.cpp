// An encode of cbor::schema into a fixed destination gives the error output_too_small as a value, so a call whose
// result nobody takes must not compile. This file holds a struct of fixed size; a struct of dynamic size has a file
// of its own, so that each form is checked alone. An encode into a std::vector gives every error as an exception,
// and its result may be left.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

struct of_fixed_size {
    std::uint32_t count;
};
CBOR_DEFINE_TYPE(of_fixed_size, 2001);

bool use(std::array<std::byte, 64> &destination, std::vector<std::byte> &grown, const of_fixed_size &value)
{
    cbor::schema::encode(grown, value);
#ifdef WRONG_USE
    cbor::schema::encode(std::span{destination}, value);
    return true;
#else
    auto r = cbor::schema::encode(std::span{destination}, value);
    return !r;
#endif
}
