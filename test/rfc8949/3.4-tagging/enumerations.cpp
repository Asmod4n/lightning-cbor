#include "structs.hpp"

TEST_CASE("an enumeration with a tag is the tag and then the number of its underlying type")
{
    CHECK(every_way_of_structs(colour::blue, colour::red) == encoded(tagged_item<std::uint8_t, 3501>{200}));
    CHECK(every_way_of_structs(level::low) == encoded(tagged_item<std::int16_t, 70001>{-5}));
    every_way_of_structs(level::high);
    const canvas value{colour::blue, {colour::red, colour::green}, colour::green};
    every_way_of_structs(value);
    every_way_of_structs(canvas{}, value);
    structs_refuse<colour>(encoded(std::uint8_t{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint8_t, 3504>{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::string, 3501>{"red"}), errc::incorrect_type,
                           size_of_a_tag, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint16_t, 3501>{256}), errc::result_out_of_range,
                           size_of_a_tag, colour::red);
    CHECK(every_way_of_structs(shade::dark) == encoded(tagged_item<std::uint8_t, 3702>{200}));
    structs_read(encoded(std::uint8_t{200}), shade::dark);
    structs_refuse<shade>(encoded(tagged_item<std::uint8_t, 3704>{2}), errc::incorrect_type, 0, shade::dark);
}
