// A path stands in the template, so the compiler reads it. A text that is not a JSONPath query of RFC 9535
// must not compile; here the member name after the dot is missing.
#include <cbor/path.hpp>

bool use(const std::vector<std::byte> &encoded, std::uint32_t &value)
{
#ifdef WRONG_USE
    auto r = cbor::structs::at_path<"$.engine.">(encoded, value);
#else
    auto r = cbor::structs::at_path<"$.engine.cc">(encoded, value);
#endif
    return !r;
}
