#include "containers.hpp"

TEST_CASE("a container of items that are absent or that hold an absent member comes back")
{
    each_sequence(std::vector<std::optional<std::uint8_t>>{4, std::nullopt});
    // The count check takes the least size of an item, so a list of the shortest items must pass it.
    const std::size_t count = 700;
    every_way_but_replace(std::vector<record>(count));
    every_way_but_replace(std::vector<std::optional<record>>(count));
    every_way_but_replace(std::map<std::uint64_t, record>{{0, {}}, {1, {}}});
}
