#include "typed_arrays.hpp"

TEST_CASE("a container of floating-point numbers is a typed array with the tag of its element")
{
    a_typed_array_comes_back<float, 85, 81>();
    a_typed_array_comes_back<double, 86, 82>();
    CHECK(every_way(std::array<double, 2>{-0.0, 1.5}) == encoded(std::vector<double>{-0.0, 1.5}));

    // A NaN keeps its bits.
    const std::vector<float> nan{
        std::bit_cast<float>(std::bit_cast<std::uint32_t>(-std::numeric_limits<float>::quiet_NaN()) | 5U)};
    const std::array<float, 1> as_an_array{nan.front()};
    std::vector<float> read;
    std::array<float, 1> read_as_an_array{};
    REQUIRE(cbor::structs::decode(encoded(nan), read));
    CHECK(encoded(read) == encoded(nan));
    REQUIRE(cbor::schema::at_path<"$.item", decltype(ways::in_a_struct(nan))>(schema_message(nan), read));
    CHECK(encoded(read) == encoded(nan));
    REQUIRE(cbor::schema::at_path<"$.item", decltype(ways::in_a_struct(as_an_array))>(
        schema_message(as_an_array), read_as_an_array));
    CHECK(encoded(read_as_an_array) == encoded(nan));
}
