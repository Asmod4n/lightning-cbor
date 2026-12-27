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
}
