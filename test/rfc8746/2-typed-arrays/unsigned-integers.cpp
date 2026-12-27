#include "typed_arrays.hpp"

// The tags stand in RFC 8746, section 2.1, tables 1 and 2. A uint8 has the further tag 68 of clamped
// arithmetic.
TEST_CASE("a container of unsigned integers is a typed array with the tag of its element")
{
    a_typed_array_comes_back<std::uint8_t, 64, 68>();
    a_typed_array_comes_back<std::uint16_t, 69, 65>();
    a_typed_array_comes_back<std::uint32_t, 70, 66>();
    a_typed_array_comes_back<std::uint64_t, 71, 67>();
    a_list_and_each_sequence(std::vector<std::uint8_t>{0, 1, 255});
    a_list_and_each_sequence(std::vector<std::uint16_t>{});
    // Longer than a block of the encoder and than a block of a std::deque.
    a_list_and_each_sequence(std::vector<std::uint16_t>(1000, 258));
    const std::vector<std::uint16_t> two{1, 515};
    CHECK(every_way(std::array<std::uint16_t, 2>{1, 515}) == encoded(two));
    const unsigned tag_of_big_endian = 65;
    const bytes big = typed_array(tag_of_big_endian, two, std::endian::big);
    structs_read(big, std::deque<std::uint16_t>{1, 515});
    structs_read(big, std::list<std::uint16_t>{1, 515});
}
