#include "structs.hpp"

namespace
{

static_assert(holds_at_compile_time(in_another_order{7, "seven"}));
static_assert(holds_at_compile_time(any_point{1, -2}));

} // namespace

TEST_CASE("a struct with a tag is the tag and then its map, and refuses another tag")
{
    const bytes plain = encoded(map_of_numbers{{"x", 3}, {"y", -4}});
    const bytes tagged = every_way(point{3, -4}, {9, 9});
    CHECK(tagged == encoded(tagged_item<map_of_numbers, 1703>{{{"x", 3}, {"y", -4}}}));
    CHECK(tagged == joined(ways::the_first(size_of_a_tag, tagged), plain));
    const bytes with_another_tag = encoded(tagged_item<map_of_numbers, 1704>{{{"x", 3}, {"y", -4}}});
    structs_refuse<point>(with_another_tag, errc::incorrect_type, 0, {9, 9});
    structs_refuse<point>(plain, errc::incorrect_type, 0, {9, 9});
    structs_refuse<plain_point>(tagged, errc::incorrect_type, 0, {9, 9});
    structs_refuse<point>(joined(ways::the_first(size_of_a_tag, tagged), encoded(1)), errc::incorrect_type,
                          size_of_a_tag, {9, 9});
    schema_refuses<point>(schema_message(any_point{3, -4}), errc::incorrect_type, 6);

    // An optional tag is written, and the item is read with it and with no tag.
    CHECK(every_way(any_point{3, -4}) == encoded(tagged_item<map_of_numbers, 3701>{{{"x", 3}, {"y", -4}}}));
    structs_read(plain, any_point{3, -4});
    structs_refuse<any_point>(with_another_tag, errc::incorrect_type, 0, {9, 9});

    const shape value{{1, -2}, {{3, 4}, {5, 6}}, {{"a", {7, 8}}, {"b", {9, 10}}}, point{11, 12}};
    every_way_but_replace(value);
    every_way_but_replace(shape{}, value);
    structs_refuse<std::vector<point>>(encoded(std::vector<any_point>{{1, 2}}), errc::incorrect_type, 1,
                                       {{3, 4}});
}
