// The API is the same for a compiler with reflection and for one without, and only reflection reads an
// annotation. So a struct that names its tag with an annotation must not compile; with a static member it must.
#include <cbor/structs.hpp>

#include <vector>

#ifdef WRONG_USE
struct [[=cbor::tag{1703}]] record {
    std::uint32_t id;
};
#else
struct record {
    static constexpr cbor::tag tag{1703};
    std::uint32_t id;
};
#endif

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
