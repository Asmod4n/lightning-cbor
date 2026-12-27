#include "structs.hpp"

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
