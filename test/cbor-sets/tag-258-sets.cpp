#include "containers.hpp"

// The registry of CBOR tags gives tag 258 to a set. A set reads an array with that tag or with no tag.
TEST_CASE("a set is an array with tag 258 and holds each element once")
{
    using set = std::set<std::string>;
    using unordered = std::unordered_set<std::string>;
    using numbers = std::set<std::uint16_t>;
    const std::size_t size_of_the_tag = 3;
    const bytes item = every_way_but_replace(set{"b", "a", "aa"}, {"before"});
    CHECK(bytes(item.begin() + size_of_the_tag, item.end()) == encoded(texts{"a", "aa", "b"}));
    const bytes tag = ways::the_first(size_of_the_tag, item);
    CHECK(static_cast<unsigned>(tag[1]) * 256 + static_cast<unsigned>(tag[2]) == 258);
    every_way_but_replace(unordered{"b", "a", "aa"}, {"before"});
    every_way_but_replace(set{});
    every_way_but_replace(numbers{1, 515, 65535}, {7});
    every_way_but_replace(std::set<std::pair<std::int32_t, std::string>>{{1, "one"}, {1, "uno"}, {2, "two"}});
    structs_read(encoded(texts{"b", "a"}), set{"a", "b"});
    structs_read(encoded(texts{"b", "a"}), unordered{"a", "b"});

    structs_refuse<set>(encoded(texts{"a", "a"}), errc::duplicate_key, 3, {"before"});
    structs_refuse<unordered>(encoded(texts{"a", "a"}), errc::duplicate_key, 3, {"before"});
    structs_refuse<set>(encoded(cbor::tagged_item<texts, 3700>{{"a"}}), errc::incorrect_type, 0);
    structs_refuse<set>(joined(tag, encoded(std::map<int, int>{{1, 2}})), errc::incorrect_type,
                        size_of_the_tag);
    structs_refuse<texts>(item, errc::incorrect_type, 0);

    // In cbor::schema a set of numbers is its tag, a count and the numbers; a set of texts is a pair of a
    // table with its count and of the texts with their count.
    const std::size_t place = ways::place_in_the_struct<set> + size_of_the_tag;
    const bytes one_number = ways::schema_item(std::uint16_t{1});
    schema_refuses<numbers>(changed(schema_message(numbers{1, 2}), place + 5 + one_number.size(), one_number),
                            errc::duplicate_key, place + 5 + one_number.size(), errc::duplicate_key);
    const std::size_t place_of_the_texts = place + 1 + 5 + 2 * 5 + 5;
    const bytes a = ways::schema_item(std::string{"a"});
    schema_refuses<set>(changed(schema_message(set{"a", "b"}), place_of_the_texts + a.size(), a),
                        errc::duplicate_key, place_of_the_texts + a.size(), errc::duplicate_key);
}
