// A wildcard and a slice of a path of cbor::schema stand on a std::vector or a std::array. On a struct they
// must not compile; on the std::vector inside it they must.
#include <cbor/schema.hpp>

#include <cstdint>
#include <vector>

struct row {
    static constexpr cbor::tag tag{2001};
    std::vector<std::uint32_t> numbers;
};
struct table {
    static constexpr cbor::tag tag{2002};
    row first;
};

std::uint32_t use(const std::vector<std::byte> &encoded)
{
    std::uint32_t sum = 0;
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<table, "$.first[*]">(encoded, [&](std::uint32_t one) { sum += one; });
#else
    auto r = cbor::schema::at_path<table, "$.first.numbers[*]">(encoded, [&](std::uint32_t one) { sum += one; });
#endif
    return r ? sum : 0;
}
