#include "containers.hpp"

TEST_CASE("a container of other items is an array of them")
{
    static_assert(holds_at_compile_time(std::array<std::string, 1>{"a"}));
    const bytes of_texts = encoded(std::tuple<std::string, std::string, std::string>{"b", "", "aa"});
    CHECK(encoded(texts{"b", "", "aa"}) == of_texts);
    CHECK(every_way_but_replace(std::array<std::string, 3>{"b", "", "aa"}) == of_texts);
    CHECK(encoded(std::vector<point>{{1, 2}}) == encoded(std::tuple<point>{{1, 2}}));
    a_list_and_each_sequence(texts{"b", "", "aa"});
    a_list_and_each_sequence(texts{});
    each_sequence(std::vector<point>{{1, -2}, {-32768, 32767}});
    each_sequence(std::vector<named>{{"a", 1}, {"", 70000}});
    each_sequence(std::vector<std::optional<std::uint8_t>>{4, std::nullopt});
    each_sequence(std::vector<std::array<std::byte, 4>>{{std::byte{1}}, {std::byte{255}}});
    // More than one block of a std::deque.
    each_sequence(std::vector<point>(300, point{1, 2}));
    every_way(std::array<point, 2>{{{1, 2}, {3, 4}}});
    every_way(std::array<std::array<float, 2>, 2>{{{1.5F, -2.5F}, {0.0F, 4.0F}}});
    every_way_but_replace(std::array<std::string, 0>{});
    every_way_but_replace(std::vector<texts>{{"a", "bc"}, {}, {"a text of some length"}});
    every_way_but_replace(std::vector<std::vector<std::uint16_t>>{{1, 2}, {}, {65535}});
    every_way_but_replace(std::vector<std::array<point, 1>>{{{{1, 2}}}, {{{3, 4}}}});

    structs_refuse<std::array<std::string, 2>>(of_texts, errc::incorrect_type, 0);
    structs_refuse<std::array<std::string, 4>>(of_texts, errc::incorrect_type, 0);
    structs_refuse<std::vector<texts>>(encoded(std::tuple<texts, std::tuple<int>>{{"a"}, {200}}),
                                       errc::incorrect_type, 5, {{"before"}});
    using keys = std::vector<std::array<std::byte, 4>>;
    structs_refuse<keys>(encoded(std::tuple<std::array<std::byte, 4>, std::array<std::byte, 5>>{}),
                         errc::incorrect_type, 6, keys(1));
    structs_refuse<std::vector<point>>(encoded(std::vector<named>{{"a", 1}}), errc::incorrect_type, 1,
                                       {{1, 2}});
}

// The count check takes the least size of an item, so a list of the shortest items must pass it.
TEST_CASE("a container of the shortest items of its type comes back")
{
    const std::size_t count = 700;
    using namespace std::chrono;
    every_way_but_replace(std::vector<record>(count));
    every_way_but_replace(std::vector<std::optional<record>>(count));
    every_way_but_replace(std::vector<three_texts>(count));
    every_way_but_replace(std::vector<sys_seconds>(count));
    every_way_but_replace(std::vector<sys_time<nanoseconds>>(count));
    every_way_but_replace(std::vector<seconds>(count));
    every_way_but_replace(std::vector<year_month_day>(count, sys_days{}));
    every_way_but_replace(std::map<std::uint64_t, record>{{0, {}}, {1, {}}});
}
