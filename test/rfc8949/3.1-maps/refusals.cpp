#include "containers.hpp"

TEST_CASE("a map holds each key once")
{
    using dictionary = std::map<std::string, std::uint16_t>;
    using numbers = std::map<std::uint16_t, std::uint16_t>;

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
