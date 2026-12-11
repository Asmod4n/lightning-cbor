// An encode of cbor::schema into a fixed destination gives the error output_too_small as a value, so a call whose
// result nobody takes must not compile. This file holds a struct of dynamic size, which has its own encode. An
// encode into a std::vector gives every error as an exception, and its result may be left.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

struct of_dynamic_size {
    std::string name;
};
CBOR_DEFINE_TYPE(of_dynamic_size, 2002);

bool use(std::array<std::byte, 64> &destination, std::vector<std::byte> &grown, const of_dynamic_size &value)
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
