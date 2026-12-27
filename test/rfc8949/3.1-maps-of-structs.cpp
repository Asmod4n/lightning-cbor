#include "structs.hpp"

namespace
{

// The head of a map of so many pairs: one byte up to 23 pairs, and five bytes from 65536 (RFC 8949, section
// 3).
bytes head_of_a_map(std::size_t pairs)
{
    std::map<std::size_t, bool> value;
    for (std::size_t i = 0; i < pairs; ++i)
        value.emplace(i, false);
    return ways::the_first(pairs < 24 ? 1 : 5, encoded(value));
}

} // namespace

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

// A peer may send a key of any type, and a value of any type under it.
TEST_CASE("a struct passes a pair of any type, and each cut inside such a pair is the end of the bytes")
{
    bytes whole = head_of_a_map(10);
    const auto add = [&](const auto &item) { whole = joined(whole, encoded(item), encoded(item)); };
    add(std::uint64_t{70000});
    add(std::int64_t{-5});
    add(bytes{std::byte{1}, std::byte{2}});
    add(std::vector<std::string>{"a", "bc"});
    add(std::vector<std::vector<std::string>>{{"a"}, {}, {"b", "c"}});
    add(map_of_numbers{{"x", 1}, {"y", -2}});
    add(tagged_item<std::string, 40000>{"tagged"});
    add(true);
    add(1.5);
    whole = joined(whole, encoded(std::string{"b"}), encoded(std::string{"c"}));
    structs_read(whole, only_b{"c"});
    for (std::size_t count = 0; count < whole.size(); ++count)
        structs_refuse<only_b>(ways::the_first(count, whole), errc::unexpected_end, count, {"before"});

    // A key and a map that claim 70000 items, and the message ends behind their head.
    const bytes head_of_an_array = ways::the_first(5, encoded(std::vector<std::string>(70000)));
    structs_refuse<only_b>(joined(head_of_a_map(1), head_of_a_map(70000)), errc::unexpected_end, 6,
                           {"before"});
    structs_refuse<only_b>(joined(head_of_a_map(1), head_of_an_array), errc::unexpected_end, 6, {"before"});
    structs_refuse<only_b>(head_of_a_map(70000), errc::unexpected_end, 5, {"before"});
}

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
