#include "structs.hpp"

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
