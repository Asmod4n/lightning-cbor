#include "structs_of_schema.hpp"

#if defined(__STDCPP_FLOAT16_T__)
TEST_CASE("a float of 16 bits comes back")
{
    using half = std::float16_t;
    using halves = std::vector<half>;
    const half nan = std::bit_cast<half>(std::uint16_t{0xfe05});
    CHECK(ways::fault_of_schema(1.5F16, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(nan, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(std::array<half, 2>{-0.25F16, 65504.0F16}, {}).way == nullptr);
    CHECK(ways::fault_of_schema(halves{0.0F16, -65504.0F16}, {}).way == nullptr);
    CHECK(ways::schema_item(1.5F16) == ways::encoded(1.5));
}
#endif
