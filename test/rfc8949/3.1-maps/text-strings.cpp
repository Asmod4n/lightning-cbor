#include "containers.hpp"

TEST_CASE("a map with text strings comes back")
{
    using dictionary = std::map<std::string, std::uint16_t>;
    a_map_comes_back(dictionary{{"", 7}, {"a", 1}, {"longer key", 65535}});
    a_map_comes_back(
        std::map<std::int64_t, std::string>{{-70000, "a"}, {-1, "b"}, {0, "c"}, {24, "e"}, {65536, "f"}});
    a_map_comes_back(std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {70000, ""}});
    every_way_of_structs(std::map<std::optional<std::string>, std::uint8_t>{{std::nullopt, 1}, {"a", 2}});
}
