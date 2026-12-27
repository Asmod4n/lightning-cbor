#include "structs.hpp"

// RFC 8949, section 3.3: null is the simple value 22. As a member of a struct an empty std::optional has no
// key.
TEST_CASE("an empty optional is null, and as a member of a struct it has no key")
{
    using number = std::optional<std::uint16_t>;
    CHECK(every_way_but_replace(number{}, 7) == encoded(nullptr));
    CHECK(every_way_but_replace(number{7}) == encoded(7));
    CHECK(every_way_but_replace(std::optional<std::string>{"text"}) == encoded(std::string{"text"}));
    every_way_but_replace(std::optional<std::string>{}, "before");
    every_way_but_replace(
        std::tuple<bool, std::optional<double>, std::optional<std::string>>{true, std::nullopt, "x"});
    every_way_but_replace(std::map<std::string, std::optional<std::int32_t>>{{"a", 1}, {"b", std::nullopt}});
    every_way_but_replace(std::optional<std::array<std::uint32_t, 3>>{{7, 8, 9}});
    every_way_but_replace(std::optional<std::vector<std::uint16_t>>{{1, 2}});
    every_way_but_replace(tagged_item<number, 3000>{std::nullopt}, {number{7}});
    structs_refuse<number>(encoded(std::string{"text"}), errc::incorrect_type, 0, 7);
    structs_refuse<std::optional<only_b>>(encoded(std::map<std::string, std::uint8_t>{{"b", 7}}),
                                          errc::incorrect_type, 3);
    const std::size_t place = ways::place_in_the_struct<number>;
    schema_refuses<number>(ways::changed(schema_message(number{7}), place, encoded(true)),
                           errc::incorrect_type, place);

    // Other libraries write an empty member as a key with null.
    const engine motor{1600, "petrol", true};
    const car without{"a car", motor, std::nullopt, {}};
    const bytes of_three = encoded(without);
    const bytes with_null = joined(head_of_a_map(4), encoded(std::string{"note"}), encoded(nullptr),
                                   std::span{of_three}.subspan(1));
    structs_read(with_null, without);
}
