#include "described_classes.hpp"

TEST_CASE("a container of described classes is a container of their aggregates")
{
    using namespace described;
    every_way_but_replace(std::vector<person>{{1, "a", 0}, {2, "b", 0}});
    every_way_but_replace(std::optional<person>{{3, "c", 0}});
    // Longer than the loop that handles many elements at once.
    every_way_but_replace(std::vector<reading>(100, {1, 1000}));
}
