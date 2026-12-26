#include "containers.hpp"

namespace
{

template <class M> void a_map_comes_back(const M &value)
{
    every_way_but_replace(value);
    every_way_but_replace(M{});
}

} // namespace

TEST_CASE("a map holds each key once")
{
    using dictionary = std::map<std::string, std::uint16_t>;
    using numbers = std::map<std::uint16_t, std::uint16_t>;
    a_map_comes_back(dictionary{{"", 7}, {"a", 1}, {"longer key", 65535}});
    a_map_comes_back(numbers{{1, 10}, {65535, 20}});
    a_map_comes_back(
        std::map<std::int64_t, std::string>{{-70000, "a"}, {-1, "b"}, {0, "c"}, {24, "e"}, {65536, "f"}});
    a_map_comes_back(std::map<std::uint16_t, point>{{1, {2, -3}}, {65535, {0, 0}}});
    a_map_comes_back(std::map<std::string, named>{{"a", {"x", 1}}, {"", {"", 2}}});
    a_map_comes_back(std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {70000, ""}});
#if defined(__cpp_lib_flat_map)
    a_map_comes_back(std::flat_map<std::int8_t, std::uint8_t>{{std::int8_t{-1}, std::uint8_t{1}},
                                                              {std::int8_t{2}, std::uint8_t{0}}});
#endif
    every_way_of_structs(std::map<std::optional<std::string>, std::uint8_t>{{std::nullopt, 1}, {"a", 2}});

    // The second pair becomes the first one. A pair of `dictionary` has three bytes here, behind a head of
    // one byte.
    const bytes two = encoded(dictionary{{"a", 1}, {"b", 2}});
    const std::size_t size_of_a_pair = 3;
    const bytes pair(two.begin() + 1, two.begin() + 1 + size_of_a_pair);
    structs_refuse<dictionary>(changed(two, 1 + size_of_a_pair, pair), errc::duplicate_key,
                               1 + size_of_a_pair, {{"before", 1}});
    structs_refuse<std::unordered_map<std::string, std::uint16_t>>(
        changed(two, 1 + size_of_a_pair, pair), errc::duplicate_key, 1 + size_of_a_pair, {{"before", 1}});
    structs_refuse<dictionary>(encoded(std::map<std::string, std::string>{{"a", "b"}}), errc::incorrect_type,
                               3);

    // In cbor::schema a map of numbers is a count and the pairs; a map with texts is a pair of a table with
    // its count and of the map with its count.
    const std::size_t place = ways::place_in_the_struct<numbers> + 5;
    const bytes one = ways::schema_item(std::uint16_t{1});
    schema_refuses<numbers>(changed(schema_message(numbers{{1, 1}, {2, 1}}), place + 2 * one.size(), one),
                            errc::duplicate_key, place + 2 * one.size(), errc::duplicate_key);
    schema_refuses<numbers>(
        changed(schema_message(numbers{{1, 1}, {2, 1}}), place, ways::schema_item(std::int16_t{-1})),
        errc::incorrect_type, place);
    const std::size_t place_of_the_texts = ways::place_in_the_struct<dictionary> + 1 + 5 + 2 * 5 + 5;
    const bytes a = ways::schema_item(std::string{"a"});
    const std::size_t size_in_the_schema = a.size() + one.size();
    schema_refuses<dictionary>(
        changed(schema_message(dictionary{{"a", 1}, {"b", 1}}), place_of_the_texts + size_in_the_schema, a),
        errc::duplicate_key, place_of_the_texts + size_in_the_schema, errc::duplicate_key);
}
