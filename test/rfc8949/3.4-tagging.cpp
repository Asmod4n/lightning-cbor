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

TEST_CASE("an enumeration with a tag is the tag and then the number of its underlying type")
{
    CHECK(every_way_of_structs(colour::blue, colour::red) == encoded(tagged_item<std::uint8_t, 3501>{200}));
    CHECK(every_way_of_structs(level::low) == encoded(tagged_item<std::int16_t, 70001>{-5}));
    every_way_of_structs(level::high);
    const canvas value{colour::blue, {colour::red, colour::green}, colour::green};
    every_way_of_structs(value);
    every_way_of_structs(canvas{}, value);
    structs_refuse<colour>(encoded(std::uint8_t{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint8_t, 3504>{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::string, 3501>{"red"}), errc::incorrect_type,
                           size_of_a_tag, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint16_t, 3501>{256}), errc::result_out_of_range,
                           size_of_a_tag, colour::red);
    CHECK(every_way_of_structs(shade::dark) == encoded(tagged_item<std::uint8_t, 3702>{200}));
    structs_read(encoded(std::uint8_t{200}), shade::dark);
    structs_refuse<shade>(encoded(tagged_item<std::uint8_t, 3704>{2}), errc::incorrect_type, 0, shade::dark);
}

TEST_CASE("a tagged item is its tag and its content, also around another tagged item")
{
    using number = tagged_item<std::uint16_t, 40000>;
    using nested = tagged_item<tagged_item<std::string, 40000>, 40001>;
    using code = tagged_item<std::string, cbor::optional_tag{3703}>;
    const bytes written = every_way(number{513}, {7});
    CHECK(written == joined(ways::the_first(size_of_a_tag, written), encoded(513)));
    every_way_but_replace(nested{{"inside"}}, {{"before"}});
    every_way_but_replace(tagged_item<std::vector<std::uint16_t>, 40000>{{1, 2}});
    structs_refuse<tagged_item<std::uint16_t, 40001>>(written, errc::incorrect_type, 0, {7});
    structs_refuse<std::uint16_t>(written, errc::incorrect_type, 0, 7);
    structs_refuse<tagged_item<std::string, 40001>>(encoded(nested{{"inside"}}), errc::incorrect_type,
                                                    size_of_a_tag);
    CHECK(every_way_but_replace(code{"a code"}) == encoded(tagged_item<std::string, 3703>{"a code"}));
    structs_read(encoded(std::string{"a code"}), code{"a code"});
    structs_refuse<code>(encoded(tagged_item<std::string, 3704>{"x"}), errc::incorrect_type, 0, {"before"});
    using text = tagged_item<std::string, 40000>;
    schema_refuses<text>(schema_message(tagged_item<std::string, 40001>{"a text"}), errc::incorrect_type,
                         ways::place_in_the_struct<text>);
}

TEST_CASE("an entry gives a member its tag, outside the tag of its type, or takes the tag of its type away")
{
    using number = tagged_item<std::uint32_t, 3732>;
    using note = tagged_item<std::string, 3734>;
    const auto by_hand = []<class Id, class Note>(const Id &id, const Note &a_note) {
        return message_by_hand<Id, Note>{id, {{{{"text", "inner"}}}}, a_note, {{"text", "bare"}}, 2, "plain"};
    };
    const message value{7, {"inner"}, "note", {"bare"}, colour::green, "plain"};
    message without = value;
    without.note.reset();
    CHECK(every_way_of_structs(value) == encoded(by_hand(number{7}, note{"note"})));
    auto same_without = by_hand(number{7}, note{});
    same_without.note.reset();
    CHECK(every_way_of_structs(without, value) == encoded(same_without));
    structs_read(encoded(by_hand(number{7}, std::string{"note"})), value);
    // The tag of `id` must come. Its item stands behind the tag, the head and the key "id", which is the
    // shortest key.
    structs_refuse<message>(encoded(by_hand(std::uint32_t{7}, note{"note"})), errc::incorrect_type,
                            size_of_a_tag + 1 + 3);
    // Structs of the least size pass the check of a count.
    every_way_of_structs(std::vector<small>(1000));
}
