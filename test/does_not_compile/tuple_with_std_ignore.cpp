// std::ignore has a type with no value. A tuple that holds it has no item at that place, so it is refused.
#include <cbor/structs.hpp>

#include <cstdint>
#include <tuple>
#include <type_traits>
#include <vector>

#ifdef WRONG_USE
using element = std::remove_cvref_t<decltype(std::ignore)>;
#else
using element = bool;
#endif

void use(std::vector<std::byte> &out, const std::tuple<std::uint32_t, element> &value)
{
    cbor::structs::encode(out, value);
}
