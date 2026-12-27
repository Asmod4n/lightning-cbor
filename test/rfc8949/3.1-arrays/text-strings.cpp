#include "containers.hpp"

TEST_CASE("a container of text strings is an array of them")
{
    static_assert(holds_at_compile_time(std::array<std::string, 1>{"a"}));
    const bytes of_texts = encoded(std::tuple<std::string, std::string, std::string>{"b", "", "aa"});
    CHECK(encoded(texts{"b", "", "aa"}) == of_texts);
    CHECK(every_way_but_replace(std::array<std::string, 3>{"b", "", "aa"}) == of_texts);
    a_list_and_each_sequence(texts{"b", "", "aa"});
    a_list_and_each_sequence(texts{});
    every_way_but_replace(std::array<std::string, 0>{});

    structs_refuse<std::array<std::string, 2>>(of_texts, errc::incorrect_type, 0);
    structs_refuse<std::array<std::string, 4>>(of_texts, errc::incorrect_type, 0);
}
