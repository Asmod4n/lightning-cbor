#include "structs_of_schema.hpp"

namespace
{

static_assert(ways::holds_at_compile_time(before_a_number<std::int16_t>{1, -2}));
static_assert(ways::holds_at_compile_time(one_text{"a"}));

} // namespace

TEST_CASE("a struct of each count of members and of members of each size comes back")
{
    CHECK(ways::encoded_by_schema(nothing{}).size() == size_of_a_tag + 1);
    CHECK(ways::encoded_by_schema(with_23{}).size() == size_of_a_tag + 1 + 23 * 2);
    CHECK(ways::encoded_by_schema(with_24{}).size() == size_of_a_tag + 2 + 23 * 2 + 1);
    CHECK(ways::fault_of_schema(nothing{}, nothing{}).way == nullptr);
    every_way(nested{{}, {}, -2});
    const mixed value{"a name", 515, {{"a", "bc"}, {"", ""}}, {{}, {}, -2}, two_texts{"d", ""}, 1.5};
    every_way_but_replace(value);
    every_way_but_replace(mixed{}, value);
#if defined(__STDCPP_FLOAT16_T__)
    using half = std::float16_t;
    using halves = std::vector<half>;
    const half nan = std::bit_cast<half>(std::uint16_t{0xfe05});
    CHECK(ways::fault_of_schema(1.5F16, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(nan, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(std::array<half, 2>{-0.25F16, 65504.0F16}, {}).way == nullptr);
    CHECK(ways::fault_of_schema(halves{0.0F16, -65504.0F16}, {}).way == nullptr);
    CHECK(ways::schema_item(1.5F16) == ways::encoded(1.5));
#endif
}
