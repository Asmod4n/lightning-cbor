#include "strings.hpp"

namespace
{

// The compiler runs every way on the two sides of the first head with a byte behind it.
static_assert(holds_at_compile_time(bytes{std::byte{1}, std::byte{255}}));
static_assert(holds_at_compile_time(std::array<std::byte, 24>{std::byte{1}}));

template <std::size_t N> void a_byte_string_of(std::size_t size_of_the_head)
{
    std::array<std::byte, N> fixed{};
    std::ranges::generate(fixed, [next = 0]() mutable { return static_cast<std::byte>(++next); });
    const bytes grown(fixed.begin(), fixed.end());
    const bytes item = every_way_of_structs(fixed);
    CHECK(item.size() == size_of_the_head + N);
    // clang does not compile a struct of cbor::schema that holds a std::array of 16 kB or more.
    if constexpr (N <= 256)
        every_way(fixed);
    CHECK(every_way_but_replace(grown, {std::byte{7}}) == item);
    CHECK(every_way_but_replace(std::span<const std::byte>{grown}) == item);
}

} // namespace

// RFC 8949, section 3: the length takes 0, 1, 2 or 4 bytes behind the initial byte.
TEST_CASE("a byte string of each size of the head")
{
    a_byte_string_of<0>(1);
    a_byte_string_of<1>(1);
    a_byte_string_of<23>(1);
    a_byte_string_of<24>(2);
    a_byte_string_of<255>(2);
    a_byte_string_of<256>(3);
    a_byte_string_of<65535>(3);
    a_byte_string_of<65536>(5);
}
