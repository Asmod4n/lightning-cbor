#include "containers.hpp"

TEST_CASE("a container of byte strings is an array of them")
{
    each_sequence(std::vector<std::array<std::byte, 4>>{{std::byte{1}}, {std::byte{255}}});
    using keys = std::vector<std::array<std::byte, 4>>;
    structs_refuse<keys>(encoded(std::tuple<std::array<std::byte, 4>, std::array<std::byte, 5>>{}),
                         errc::incorrect_type, 6, keys(1));
}
