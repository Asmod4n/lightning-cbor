#include "structs.hpp"

TEST_CASE("a struct is the map of its members and comes back")
{
    const car with_a_note{"a car", {1600, "petrol", true}, "a note", {"red", "fast"}};
    every_way_of_structs(with_a_note);
    every_way_of_structs(car{"a car", {1600, "petrol", true}, std::nullopt, {}}, with_a_note);
    using numbers = std::numeric_limits<std::int64_t>;
    every_way_of_structs(every_scalar{std::numeric_limits<std::uint64_t>::max(), -128, numbers::min(), true,
                                      nullptr, 1.5F, 1.1});
    every_way_of_structs(every_scalar{});
    CHECK(every_way_of_structs(plain_point{3, -4}) == encoded(map_of_numbers{{"x", 3}, {"y", -4}}));
}

TEST_CASE("a struct passes a key that no member has, and refuses a missing and a repeated one")
{
    structs_read(encoded(map_of_texts{{"a", "A"}, {"b", "B"}, {"c", "C"}}), only_b{"B"});
    structs_refuse<only_b>(encoded(map_of_texts{{"a", "A"}, {"c", "C"}}), errc::key_not_found, 0, {"before"});
    const bytes two = encoded(map_of_texts{{"b", "B"}, {"c", "C"}});
    const std::size_t size_of_a_pair = 4;
    const bytes first_pair(two.begin() + 1, two.begin() + 1 + size_of_a_pair);
    structs_refuse<only_b>(ways::changed(two, 1 + size_of_a_pair, first_pair), errc::duplicate_key,
                           1 + size_of_a_pair, {"before"});
    // The error of a member stands at its item, behind the head, the key "a", its number and the key "b".
    structs_refuse<only_b>(encoded(std::map<std::string, std::uint8_t>{{"a", 1}, {"b", 2}}),
                           errc::incorrect_type, 1 + 2 + 1 + 2);
    structs_refuse<only_b>(encoded(std::vector<std::string>{"b", "B"}), errc::incorrect_type, 0);
}

// A struct with no member is the empty map. Its functions get an empty list of members, and a parameter that
// no member uses is a warning, which this build turns into an error.
struct with_no_member {
    bool operator==(const with_no_member &) const = default;
};

TEST_CASE("a struct with no member is the empty map")
{
    CHECK(every_way_of_structs(with_no_member{}) == encoded(map_of_texts{}));
    structs_read(encoded(map_of_texts{{"a", "A"}}), with_no_member{});
}
