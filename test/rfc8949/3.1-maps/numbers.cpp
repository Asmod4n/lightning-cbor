#include "containers.hpp"

TEST_CASE("a map of numbers to numbers comes back")
{
    using numbers = std::map<std::uint16_t, std::uint16_t>;
    a_map_comes_back(numbers{{1, 10}, {65535, 20}});
#if defined(__cpp_lib_flat_map)
    a_map_comes_back(std::flat_map<std::int8_t, std::uint8_t>{{std::int8_t{-1}, std::uint8_t{1}},
                                                              {std::int8_t{2}, std::uint8_t{0}}});
#endif
}
