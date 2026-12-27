#include "containers.hpp"

TEST_CASE("a map of structs comes back")
{
    a_map_comes_back(std::map<std::uint16_t, point>{{1, {2, -3}}, {65535, {0, 0}}});
    a_map_comes_back(std::map<std::string, named>{{"a", {"x", 1}}, {"", {"", 2}}});
}
