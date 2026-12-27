#include "pets.hpp"

TEST_CASE("each kind of type is an alternative beside others")
{
    using seconds = std::chrono::sys_seconds;
    using set = std::set<std::string>;
    using time_or_set = std::variant<seconds, set>;
    every_way_but_replace(time_or_set{seconds{std::chrono::seconds{1}}}, set{"before"});
    every_way_but_replace(time_or_set{set{"a", "b"}});
    using fine = std::chrono::sys_time<std::chrono::milliseconds>;
    using time_or_text = std::variant<std::string, fine, std::chrono::year_month_day>;
    every_way_but_replace(time_or_text{fine{std::chrono::milliseconds{-1500}}}, "before");
    every_way_but_replace(time_or_text{std::chrono::year{1980} / 12 / 8}, "before");
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 wide;
    using time_or_integer = std::variant<seconds, wide>;
    every_way_of_structs(time_or_integer{seconds{std::chrono::seconds{1}}}, wide{1});
    every_way_of_structs(time_or_integer{wide{5}});
    every_way_of_structs(time_or_integer{wide{std::numeric_limits<std::uint64_t>::max()} + 1});
#endif
    using colour_or_number = std::variant<std::uint8_t, colour>;
    every_way_of_structs(colour_or_number{colour::blue});
    every_way_of_structs(colour_or_number{std::uint8_t{200}}, colour::red);
    structs_refuse<colour_or_number>(encoded(tagged_item<std::string, 3105>{"red"}), errc::incorrect_type,
                                     size_of_a_tag, colour::red);
    using maybe_text = std::variant<std::optional<std::string>, std::uint8_t>;
    every_way_but_replace(maybe_text{std::optional<std::string>{}}, std::uint8_t{1});
    every_way_but_replace(maybe_text{std::optional<std::string>{"a"}}, std::uint8_t{1});
    every_way_but_replace(maybe_text{std::uint8_t{7}});
    using nested = std::variant<std::variant<std::string, bool>, std::uint8_t>;
    every_way_but_replace(nested{std::variant<std::string, bool>{true}}, std::uint8_t{1});
    every_way_but_replace(nested{std::variant<std::string, bool>{"b"}}, std::uint8_t{1});
    using key = std::variant<std::uint64_t, std::string>;
    every_way_but_replace(std::map<key, std::int64_t>{{key{std::uint64_t{1}}, 10}, {key{"a"}, 20}});
    using mixed = std::variant<snail, std::int64_t, std::string>;
    every_way_but_replace(std::vector<mixed>{snail{1}, std::int64_t{-3}, "s"});
    using empty_or = std::variant<std::monostate, std::uint16_t>;
    CHECK(ways::fault_of_schema(std::vector<empty_or>{std::monostate{}, std::uint16_t{515}}, {}).way ==
          nullptr);

    using text_or_point = std::variant<std::string, any_point>;
    every_way_but_replace(text_or_point{any_point{3, 4}}, "before");
    structs_read(encoded(plain_point{1, 2}), text_or_point{any_point{1, 2}});
    using number_or_code = std::variant<std::uint8_t, tagged_item<std::string, cbor::optional_tag{3700}>>;
    every_way_but_replace(number_or_code{tagged_item<std::string, cbor::optional_tag{3700}>{"tagged"}});
    structs_read(encoded(std::string{"plain"}),
                 number_or_code{tagged_item<std::string, cbor::optional_tag{3700}>{"plain"}});
    structs_refuse<number_or_code>(encoded(tagged_item<int, 3700>{5}), errc::incorrect_type, size_of_a_tag,
                                   std::uint8_t{1});
    // The count of the array selects one of two structs with elements.
    using either = std::variant<array_of_three, array_of_two>;
    every_way_of_structs(either{array_of_two{3, 4}});
    every_way_of_structs(either{array_of_three{"a", "b", "c"}}, array_of_two{});
    structs_read(encoded(std::vector<std::string>{"a", "b", "c"}), either{array_of_three{"a", "b", "c"}});
    structs_refuse<either>(encoded(std::vector<std::string>{"a"}), errc::incorrect_type, 0,
                           array_of_two{1, 2});
}
