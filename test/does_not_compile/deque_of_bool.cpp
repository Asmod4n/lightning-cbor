// A std::vector<bool> is no data item of cbor::structs, and a std::deque<bool> must not differ from it: one
// rule holds for every container. A std::deque of texts must compile.
#include <cbor/structs.hpp>

#include <deque>
#include <string>
#include <vector>

struct record {
#ifdef WRONG_USE
    std::deque<bool> flags;
#else
    std::deque<std::string> flags;
#endif
};

bool use(const std::vector<std::byte> &encoded, record &value)
{
    auto r = cbor::structs::decode(encoded, value);
    return !r;
}
