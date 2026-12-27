#include "containers.hpp"

TEST_CASE("a container of structs with text strings is an array of them")
{
    each_sequence(std::vector<named>{{"a", 1}, {"", 70000}});
    // The count check takes the least size of an item, so a list of the shortest items must pass it.
    const std::size_t count = 700;
    every_way_but_replace(std::vector<three_texts>(count));
}
