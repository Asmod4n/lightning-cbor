#include "containers.hpp"

TEST_CASE("a container of containers is an array of arrays")
{
    every_way(std::array<std::array<float, 2>, 2>{{{1.5F, -2.5F}, {0.0F, 4.0F}}});
    every_way_but_replace(std::vector<texts>{{"a", "bc"}, {}, {"a text of some length"}});
    every_way_but_replace(std::vector<std::vector<std::uint16_t>>{{1, 2}, {}, {65535}});
    every_way_but_replace(std::vector<std::array<point, 1>>{{{{1, 2}}}, {{{3, 4}}}});
    structs_refuse<std::vector<texts>>(encoded(std::tuple<texts, std::tuple<int>>{{"a"}, {200}}),
                                       errc::incorrect_type, 5, {{"before"}});
}
