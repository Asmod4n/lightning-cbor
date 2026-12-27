#include "structs.hpp"

TEST_CASE("a tuple and a pair are the array of their items")
{
    using numbers_and_text =
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::string>;
    static_assert(
        holds_at_compile_time(std::tuple<std::uint8_t, std::pair<bool, std::int16_t>>{200, {true, -2}}));
    const numbers_and_text value{7, {"inside", {false, -300}}, "after"};
    const bytes written = every_way_but_replace(value);
    CHECK(every_way(std::tuple<>{}) == encoded(std::vector<std::string>{}));
    CHECK(every_way_but_replace(std::pair<std::string, std::string>{"a", "bc"}) ==
          encoded(std::vector<std::string>{"a", "bc"}));
    every_way(std::pair<std::uint16_t, double>{640, 1.5});
    every_way_but_replace(std::vector<std::pair<std::int32_t, std::string>>{{1, "one"}, {-2, "two"}});
    every_way_but_replace(
        std::map<std::string, std::tuple<std::uint8_t, bool>>{{"x", {1, true}}, {"y", {2, false}}});
    structs_refuse<std::tuple<std::string>>(encoded(std::vector<std::string>{"a", "bc"}),
                                            errc::incorrect_type, 0, {"before"});
    structs_refuse<std::tuple<std::string, std::string, std::string>>(
        encoded(std::vector<std::string>{"a", "bc"}), errc::incorrect_type, 0);
    // The bool stands behind the heads of the arrays, the number 7 and the text "inside".
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<std::string, std::int16_t>>, std::string>>(
        written, errc::incorrect_type, 1 + 1 + 1 + 7 + 1);
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::uint8_t>>(
        written, errc::incorrect_type, written.size() - encoded(std::string{"after"}).size());
}
