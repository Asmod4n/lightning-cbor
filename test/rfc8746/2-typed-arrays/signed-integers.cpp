#include "typed_arrays.hpp"

// The tags stand in RFC 8746, section 2.1, tables 1 and 2.
TEST_CASE("a container of signed integers is a typed array with the tag of its element")
{
    a_typed_array_comes_back<std::int8_t, 72, 72>();
    a_typed_array_comes_back<std::int16_t, 77, 73>();
    a_typed_array_comes_back<std::int32_t, 78, 74>();
    a_typed_array_comes_back<std::int64_t, 79, 75>();
    CHECK(encoded(std::vector<long long>{7}) == encoded(std::vector<long>{7}));
}
