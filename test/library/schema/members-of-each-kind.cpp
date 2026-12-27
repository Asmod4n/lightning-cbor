#include "structs_of_schema.hpp"

TEST_CASE("a struct with a member of each kind comes back")
{
    const mixed value{"a name", 515, {{"a", "bc"}, {"", ""}}, {{}, {}, -2}, two_texts{"d", ""}, 1.5};
    every_way_but_replace(value);
    every_way_but_replace(mixed{}, value);
}
