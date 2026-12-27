#include "strings.hpp"

namespace
{

// The compiler runs every way on the two sides of the first head with a byte behind it.
static_assert(holds_at_compile_time(std::string{"twenty-three characters"}));
static_assert(holds_at_compile_time(std::string{"twenty-four characters.."}));

template <std::size_t N> void a_text_string_of(std::size_t size_of_the_head)
{
    const std::string text(N, 'x');
    CHECK(every_way_but_replace(text, "before").size() == size_of_the_head + N);
    CHECK(every_way_but_replace(std::string_view{text}) == encoded(text));
    // A small item stands on each side of the long one, so the encoder must keep their order.
    CHECK(encoded(std::tuple<std::uint8_t, std::string, std::uint8_t>{1, text, 3}) ==
          ways::between_two_numbers(encoded(text)));
}

} // namespace

// RFC 8949, section 3: the length takes 0, 1, 2 or 4 bytes behind the initial byte.
TEST_CASE("a text string of each size of the head")
{
    a_text_string_of<0>(1);
    a_text_string_of<1>(1);
    a_text_string_of<23>(1);
    a_text_string_of<24>(2);
    a_text_string_of<255>(2);
    a_text_string_of<256>(3);
    a_text_string_of<65535>(3);
    a_text_string_of<65536>(5);
}
