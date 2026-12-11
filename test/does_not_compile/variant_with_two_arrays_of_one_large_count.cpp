// A struct with elements and no tag takes an array of exactly its count, and so does a std::tuple. With 24 items
// or more the count stands in bytes behind the initial byte, so the check of the variant must try that count as
// well: two alternatives that take one array of 24 items must not compile; a text beside the struct must.
#include <cbor/structs.hpp>

#include <cstdint>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

struct wide {
    std::uint8_t a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x;
};
CBOR_DEFINE_TYPE_ELEMENTS(wide, cbor::untagged, a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r, s, t, u, v, w, x);

using u8 = std::uint8_t;
#ifdef WRONG_USE
using either = std::variant<wide, std::tuple<u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8,
                                             u8, u8, u8, u8, u8, u8>>;
#else
using either = std::variant<wide, std::string>;
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, either{});
}
