#include "pets.hpp"

namespace
{

static_assert(holds_at_compile_time(std::variant<snail, fish>{fish{7}}));

} // namespace

TEST_CASE("a tag selects the alternative, and the bytes are the bytes of the alternative alone")
{
    const pet before{cat{"before", true}};
    CHECK(every_way_but_replace(pet{dog{"rex", 4}}, before) == encoded(dog{"rex", 4}));
    CHECK(every_way_but_replace(pet{cat{"tom", true}}) == encoded(cat{"tom", true}));
    CHECK(every_way_but_replace(pet{fish{7}}, before) == encoded(fish{7}));
    CHECK(every_way_but_replace(pet{bird{"tweet"}}, before) == encoded(bird{"tweet"}));
    CHECK(every_way_but_replace(pet{snail{1}}, before) == encoded(snail{1}));
    CHECK(every_way_but_replace(pet{code{"abc"}}, before) == encoded(code{"abc"}));
    CHECK(ways::schema_item(pet{bird{"tweet"}}) == ways::schema_item(bird{"tweet"}));
    const owner value{"ann",
                      dog{"rex", 4},
                      {cat{"tom", false}, snail{2}, dog{"b", 3}},
                      {{1, fish{2}}, {2, code{"q"}}},
                      bird{"la"}};
    every_way_but_replace(value);
    every_way_but_replace(owner{"ann", snail{1}, {}, {}, std::nullopt}, value);

    using two = std::variant<dog, cat>;
    structs_refuse<two>(encoded(fish{3}), errc::incorrect_type, 0, cat{"before", true});
    structs_refuse<two>(encoded(std::map<std::string, std::string>{{"name", "x"}}), errc::incorrect_type, 0,
                        cat{"before", true});
    // The tag of a cat before a text: the error stands at the content.
    const bytes text_as_a_cat =
        joined(ways::the_first(size_of_a_tag, encoded(cat{})), encoded(std::string{"abc"}));
    structs_refuse<std::variant<dog, cat, code>>(text_as_a_cat, errc::incorrect_type, size_of_a_tag,
                                                 code{"before"});
    // In cbor::schema the tag selects the read that runs, so the unverified read refuses another tag too.
    schema_refuses<two>(schema_message(pet{code{"abc"}}), errc::incorrect_type,
                        ways::place_in_the_struct<two>, errc::incorrect_type);
}
