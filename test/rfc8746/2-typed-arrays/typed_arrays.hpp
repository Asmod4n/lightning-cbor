#pragma once
#include "containers.hpp"

namespace
{

// RFC 8746, section 2: the tag of the element type, and a byte string of the elements.
template <class E> bytes typed_array(unsigned tag, const std::vector<E> &value, std::endian order)
{
    const unsigned tag_with_one_byte = (6U << 5) | 24U;
    bytes content;
    for (const E &element : value) {
        auto one = std::bit_cast<std::array<std::byte, sizeof(E)>>(element);
        if (order != std::endian::native)
            std::ranges::reverse(one);
        content = joined(content, one);
    }
    return joined(bytes{static_cast<std::byte>(tag_with_one_byte), static_cast<std::byte>(tag)},
                  encoded(content));
}

// The compiler sends the std::array of each number through every way.
template <class E, unsigned Tag, unsigned TagOfBigEndian> void a_typed_array_comes_back()
{
    using limits = std::numeric_limits<E>;
    static_assert(holds_at_compile_time(std::array<E, 2>{limits::lowest(), limits::max()}));
    const std::array<E, 4> fixed{limits::lowest(), E{0}, limits::max(), E{1}};
    const std::vector<E> value(fixed.begin(), fixed.end());
    const bytes item = typed_array(Tag, value, std::endian::little);
    CHECK(every_way_but_replace(value) == item);
    CHECK(encoded(fixed) == item);
    every_way_but_replace(std::vector<E>{});
    const bytes big = typed_array(TagOfBigEndian, value, std::endian::big);
    structs_read(big, value);
    structs_read(big, fixed);
}

} // namespace
