#include "structs_of_schema.hpp"

namespace
{

// A uint32 and an int32 have the same width, so `large` has the bytes of Signed up to the number that is too
// large. That number starts one byte before the first byte in which it differs from the small one.
template <class Signed, class Unsigned>
void a_number_out_of_range_is_refused(const Unsigned &small, const Unsigned &large,
                                      std::source_location row = std::source_location::current())
{
    const bytes good = schema_message(small);
    const bytes wrong = schema_message(large);
    const auto first_difference = std::ranges::mismatch(good, wrong).in1 - good.begin();
    decltype(ways::in_a_struct(Signed{})) read{};
    CHECK(cbor::schema::decode(good, read));
    schema_refuses<Signed>(wrong, errc::result_out_of_range, static_cast<std::size_t>(first_difference) - 1,
                           errc{}, row);
}

} // namespace

TEST_CASE("a number that the type does not hold is refused at its place inside each shape")
{
    using u = std::uint32_t;
    using i = std::int32_t;
    const u large = 4000000000U;
    a_number_out_of_range_is_refused<before_a_number<i>>(before_a_number<u>{1, 5},
                                                         before_a_number<u>{1, large});
    a_number_out_of_range_is_refused<text_before_a_number<i>>(text_before_a_number<u>{"a", 5},
                                                              text_before_a_number<u>{"a", large});
    a_number_out_of_range_is_refused<text_before_a_number<before_a_number<i>>>(
        text_before_a_number<before_a_number<u>>{"a", {1, 5}},
        text_before_a_number<before_a_number<u>>{"a", {1, large}});
    a_number_out_of_range_is_refused<std::vector<before_a_number<i>>>(
        std::vector<before_a_number<u>>{{1, 5}, {2, 5}}, std::vector<before_a_number<u>>{{1, 5}, {2, large}});
    a_number_out_of_range_is_refused<std::vector<text_before_a_number<i>>>(
        std::vector<text_before_a_number<u>>{{"a", 5}, {"bc", 5}},
        std::vector<text_before_a_number<u>>{{"a", 5}, {"bc", large}});
    a_number_out_of_range_is_refused<std::array<text_before_a_number<i>, 2>>(
        std::array<text_before_a_number<u>, 2>{{{"a", 5}, {"bc", 5}}},
        std::array<text_before_a_number<u>, 2>{{{"a", 5}, {"bc", large}}});
    a_number_out_of_range_is_refused<std::optional<i>>(std::optional<u>{5}, std::optional<u>{large});
    a_number_out_of_range_is_refused<std::optional<text_before_a_number<i>>>(
        std::optional<text_before_a_number<u>>{{"a", 5}},
        std::optional<text_before_a_number<u>>{{"a", large}});
    a_number_out_of_range_is_refused<std::variant<std::string, i>>(std::variant<std::string, u>{u{5}},
                                                                   std::variant<std::string, u>{large});
    a_number_out_of_range_is_refused<std::map<std::string, i>>(
        std::map<std::string, u>{{"a", 5}, {"b", 5}}, std::map<std::string, u>{{"a", 5}, {"b", large}});
    a_number_out_of_range_is_refused<std::map<std::uint16_t, i>>(
        std::map<std::uint16_t, u>{{1, 5}, {2, 5}}, std::map<std::uint16_t, u>{{1, 5}, {2, large}});
    a_number_out_of_range_is_refused<cbor::tagged_item<i, 40000>>(cbor::tagged_item<u, 40000>{5},
                                                                  cbor::tagged_item<u, 40000>{large});
    a_number_out_of_range_is_refused<std::tuple<std::string, i, std::string>>(
        std::tuple<std::string, u, std::string>{"a", 5, "b"},
        std::tuple<std::string, u, std::string>{"a", large, "b"});
}
