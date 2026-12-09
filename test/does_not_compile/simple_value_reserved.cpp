// The numbers 24 to 31 are reserved (RFC 8949, Table 4). A constant cbor::simple_value of such a number must not
// compile; a constant of an unassigned number must.
#include <cbor/core.hpp>

#include <cstdint>

#ifdef WRONG_USE
constexpr cbor::simple_value reserved{std::uint8_t{24}};
#else
constexpr cbor::simple_value reserved{std::uint8_t{32}};
#endif

std::uint8_t use() { return reserved.number(); }
