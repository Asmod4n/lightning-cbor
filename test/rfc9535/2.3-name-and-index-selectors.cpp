#include "paths.hpp"

namespace
{

static_assert([] {
    const std::vector<texts> rows{{"a", "b"}, {"c", "d"}};
    return gives<"$[1][0]">(encoded(rows), std::string{"c"}, 7);
}());

} // namespace

TEST_CASE("a path gives the item that it names")
{
    // The examples of RFC 8949, Appendix A, that nest arrays and maps. Each head and each number here has one
    // byte.
    const bytes arrays =
        encoded(std::tuple<int, std::pair<int, int>, std::pair<int, int>>{1, {2, 3}, {4, 5}});
    CHECK(gives<"$[0]">(arrays, 1, 1));
    CHECK(gives<"$[2][0]">(arrays, 4, 6));
    CHECK(gives<"$[-1][-1]">(arrays, 5, 7));
    CHECK(gives<"$[1]">(arrays, std::pair<int, int>{2, 3}, 2));
    std::tuple<int, std::pair<int, int>, std::pair<int, int>> root;
    CHECK(at_path<"$">(arrays, root));
    CHECK(encoded(root) == arrays);
    const bytes maps = encoded(std::tuple<std::string, map_of_texts>{"a", {{"b", "c"}, {"d", "e"}}});
    CHECK(gives<"$[1].b">(maps, std::string{"c"}, 6));
    CHECK(gives<"$[1]['d']">(maps, std::string{"e"}, 10));
    CHECK(gives<"$[ 1 ][\"d\"]">(maps, std::string{"e"}, 10));

    // An integer in brackets is a key of a map too, and a text of the same digits is another key.
    const bytes integers =
        encoded(map_of_numbers{{0, "zero"}, {1, "one"}, {-1, "minus one"}, {-70000, "far"}});
    CHECK(gives<"$[-70000]">(integers, std::string{"far"}, 1 + 5));
    CHECK(gives<"$[-1]">(integers, std::string{"minus one"}, 10 + 1));
    CHECK(gives<"$[0]">(integers, std::string{"zero"}, 21 + 1));
    CHECK(gives<"$[1]">(integers, std::string{"one"}, 27 + 1));
    CHECK(fails<"$[2]">(integers, std::string{"before"}, errc::path_not_found, 0));
    CHECK(fails<"$['1']">(integers, std::string{"before"}, errc::path_not_found, 0));
    const bytes digits = encoded(map_of_texts{{"1", "text"}});
    CHECK(gives<"$['1']">(digits, std::string{"text"}, 3));
    CHECK(fails<"$[1]">(digits, std::string{"before"}, errc::path_not_found, 0));

    // A tag is no step of a path. The path passes items of any depth, and a key that is an array.
    using tagged = cbor::tagged_item<cbor::tagged_item<map_of_texts, 40000>, 70000>;
    const bytes behind_tags = encoded(tagged{{{{"a", "b"}, {"c", "d"}}}});
    CHECK(gives<"$.c">(behind_tags, std::string{"d"}, behind_tags.size() - 2));
    using nested = std::vector<std::vector<std::map<std::string, std::vector<std::uint16_t>>>>;
    const bytes behind_a_deep_item = encoded(std::tuple<nested, tagged, std::string>{
        {{{{"a", {1, 2}}, {"b", {}}}, {}}, {{{"c", {65535}}}}}, {}, "last"});
    CHECK(gives<"$[2]">(behind_a_deep_item, std::string{"last"}, behind_a_deep_item.size() - 5));
    const bytes with_an_array_as_key =
        encoded(std::map<std::tuple<int, int>, std::string>{{{1, 2}, "under an array"}});
    CHECK(fails<"$.a">(with_an_array_as_key, std::string{"before"}, errc::path_not_found, 0));
    CHECK(fails<"$[1]">(with_an_array_as_key, std::string{"before"}, errc::path_not_found, 0));

    CHECK(fails<"$[3]">(arrays, 7, errc::path_not_found, 0));
    CHECK(fails<"$[1][2]">(arrays, 7, errc::path_not_found, 2));
    CHECK(fails<"$[1][-3]">(arrays, 7, errc::path_not_found, 2));
    CHECK(fails<"$[1].c">(maps, std::string{"before"}, errc::path_not_found, 3));
    CHECK(fails<"$[1].b.x">(maps, std::string{"before"}, errc::incorrect_type, 6));
    CHECK(fails<"$[0]">(arrays, std::string{"before"}, errc::incorrect_type, 1));
    CHECK(fails<"$[0]">(encoded(texts{}), std::string{"before"}, errc::path_not_found, 0));
    CHECK(fails<"$.a">(encoded(map_of_texts{}), std::string{"before"}, errc::path_not_found, 0));
}

TEST_CASE("a pair of braces takes its index from an argument of the call")
{
    const bytes rows = encoded(std::vector<texts>{{"a", "b", "c"}, {}, {"d", "e"}});
    CHECK(gives<"$[{}][{}]">(rows, std::string{"b"}, 4, 0, 1U));
    CHECK(gives<"$[0][{}]">(rows, std::string{"c"}, 6, std::size_t{2}));
    CHECK(gives<"$[{}][{}]">(rows, std::string{"e"}, 12, -1, -1));
    CHECK(gives<"$[{}][{}]">(rows, std::string{"d"}, 10, -1, -2));
    for (const std::int64_t outside :
         {std::int64_t{3}, std::int64_t{-4}, std::numeric_limits<std::int64_t>::min()})
        CHECK(fails<"$[0][{}]">(rows, std::string{"before"}, errc::path_not_found, 1, outside));
    CHECK(fails<"$[{}]">(rows, texts{"before"}, errc::path_not_found, 0,
                         std::numeric_limits<std::uint64_t>::max()));
}
