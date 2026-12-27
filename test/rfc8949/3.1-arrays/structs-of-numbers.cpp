#include "containers.hpp"

TEST_CASE("a container of structs of numbers is an array of them")
{
    CHECK(encoded(std::vector<point>{{1, 2}}) == encoded(std::tuple<point>{{1, 2}}));
    each_sequence(std::vector<point>{{1, -2}, {-32768, 32767}});
    // More than one block of a std::deque.
    each_sequence(std::vector<point>(300, point{1, 2}));
    every_way(std::array<point, 2>{{{1, 2}, {3, 4}}});
    structs_refuse<std::vector<point>>(encoded(std::vector<named>{{"a", 1}}), errc::incorrect_type, 1,
                                       {{1, 2}});
}
