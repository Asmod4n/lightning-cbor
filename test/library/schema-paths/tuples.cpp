#include "lots.hpp"

namespace
{

// A tuple has no table, so a path passes each element before its own. Each element here has another way to be
// passed.
struct point {
    std::int16_t x;
    std::int16_t y;
    bool operator==(const point &) const = default;
};
struct two_texts {
    std::string first, second;
    bool operator==(const two_texts &) const = default;
};
using by_tag = std::variant<point, two_texts>;
using many =
    std::tuple<std::vector<std::string>, std::optional<std::string>, std::variant<std::uint8_t, std::string>,
               std::map<std::string, std::uint8_t>, two_texts, std::vector<std::vector<std::uint16_t>>,
               std::array<std::string, 2>, std::tuple<std::string, std::uint8_t>,
               cbor::tagged_item<std::string, 40000>, by_tag, std::deque<point>, std::list<std::uint16_t>,
               std::set<std::uint16_t>, std::set<std::string>, std::map<std::uint8_t, point>, std::uint16_t>;

} // namespace
CBOR_DEFINE_TYPE(point, 2310);
CBOR_DEFINE_TYPE(two_texts, 2311);

TEST_CASE("a path into a tuple passes an element of each kind of dynamic size")
{
    using root = ways::holds_before_a_text<many>;
    const many full{{"a", "bc"},      "full",
                    "chosen",         {{"k", 1}, {"l", 2}},
                    {"x", "yz"},      {{1, 2}, {}, {3}},
                    {"p", "q"},       {"inner", 5},
                    {"tagged"},       two_texts{"by", "tag"},
                    {{1, 2}, {3, 4}}, {5, 6, 7},
                    {8, 9},           {"s", "t"},
                    {{1, {5, 6}}},    4660};
    many empty{};
    std::get<15>(empty) = 22136;
    CHECK(gives_the_member<"$.item[15]", root>(ways::schema_message(full), std::uint16_t{4660}));
    CHECK(gives_the_member<"$.item[-1]", root>(ways::schema_message(empty), std::uint16_t{22136}));
    CHECK(gives_the_member<"$.item[7][1]", root>(ways::schema_message(full), std::uint8_t{5}));

    // An index that names no alternative gives no end of the variant. The index is a number of one byte
    // behind two heads.
    const bytes message = ways::schema_message(full);
    const std::size_t place_of_the_index =
        place_of<"$.item[2]", root, std::tuple_element_t<2, many>>(message) + 2;
    const bytes wrong = changed(message, place_of_the_index, {std::byte{9}});
    CHECK(fails<"$.item[15]", root>(wrong, std::uint16_t{7}, errc::unexpected_end, wrong.size(),
                                    errc::unexpected_end));
    const std::size_t place = ways::place_in_the_struct<many>;
    CHECK(fails<"$.item[15]", root>(changed(message, place, ways::encoded(true)), std::uint16_t{7},
                                    errc::incorrect_type, place, errc{}));
}
