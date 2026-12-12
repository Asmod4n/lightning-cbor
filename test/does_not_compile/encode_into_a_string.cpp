// An encode appends to a std::vector and writes over a range of a fixed size. A std::string can grow, as a
// std::vector can, but it has no appending form, so a reader could not know which of the two it does. It must not
// compile.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string>

bool use(std::array<char, 9> &fixed, std::string &text, std::uint32_t value)
{
#ifdef WRONG_USE
    static_cast<void>(fixed);
    auto r = cbor::structs::encode(text, value);
#else
    static_cast<void>(text);
    auto r = cbor::structs::encode(fixed, value);
#endif
    return !r;
}
