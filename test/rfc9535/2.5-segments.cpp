#include "paths.hpp"

namespace
{

static_assert([] {
    const std::vector<texts> rows{{"a", "b"}, {"c"}};
    return selects<"$[*][0]">(encoded(rows), {"a", "c"});
}());

} // namespace

// The declaration says: an element that does not hold the item that the rest of the path names gives no call.
TEST_CASE("a walk nests selectors and passes an element that does not hold the item")
{
    const bytes rows = encoded(std::vector<texts>{{"a", "b"}, {}, {"c", "d", "e"}});
    CHECK(selects<"$[*][*]">(rows, {"a", "b", "c", "d", "e"}));
    CHECK(selects<"$[*][1:]">(rows, {"b", "d", "e"}));
    CHECK(selects<"$[::2][0]">(rows, {"a", "c"}));
    CHECK(selects<"$[*][1]">(rows, {"b", "d"}));
    CHECK(selects<"$[*][-3]">(rows, {"c"}));
    CHECK(selects<"$[2][*]">(rows, {"c", "d", "e"}, 7));
    std::vector<texts> whole_rows;
    CHECK(at_path<"$[*]">(rows, [&](const texts &row) { whole_rows.push_back(row); }));
    CHECK(whole_rows == std::vector<texts>{{"a", "b"}, {}, {"c", "d", "e"}});
    texts got;
    CHECK(at_path<"$[{}][*]">(rows, [&](const std::string &text) { got.push_back(text); }, -1));
    CHECK(got == texts{"c", "d", "e"});
    CHECK(walk<"$[9][*]">(rows, got).ec == errc::path_not_found);

    using map_of_maps = std::map<std::string, map_of_texts>;
    CHECK(selects<"$[*].b">(encoded(std::vector<map_of_texts>{
                                {{"a", "1"}, {"b", "first"}}, {{"a", "2"}}, {{"b", "third"}, {"c", "3"}}}),
                            {"first", "third"}));
    CHECK(selects<"$[*].b.c">(
        encoded(std::vector<map_of_maps>{{{"a", {{"c", "x"}}}, {"b", {{"c", "first"}, {"d", "y"}}}},
                                         {{"b", {{"d", "no c"}}}, {"z", {{"c", "another map"}}}},
                                         {{"b", {{"c", "third"}}}}}),
        {"first", "third"}));
    using nested = std::vector<std::vector<texts>>;
    CHECK(selects<"$[1:2]">(encoded(std::tuple<nested, std::string, nested>{
                                {{{"x", "y"}, {}}, {{"z"}}}, "the item", {{{"behind"}}}}),
                            {"the item"}));
    CHECK(selects<"$[*]">(encoded(cbor::tagged_item<cbor::tagged_item<texts, 70000>, 1234>{{{"a", "b"}}}),
                          {"a", "b"}));
    // A map with one key two times: the name takes the first one, and the walk passes the second one.
    bytes twice = encoded(std::vector<map_of_texts>{{{"a", "x"}, {"b", "y"}}, {{"a", "z"}}});
    twice = ways::changed(twice, 2 + 4, encoded(std::string{"a"}));
    CHECK(selects<"$[*].a">(twice, {"x", "z"}));
}

TEST_CASE("an error and an exception end a walk after the calls before them")
{
    const bytes mixed =
        encoded(std::tuple<texts, texts, std::vector<texts>, texts>{{"a"}, {"b"}, {{"no text"}}, {"d"}});
    texts got;
    const auto r = walk<"$[*][0]">(mixed, got);
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.offset == 1 + 3 + 3 + 1);
    CHECK(got == texts{"a", "b"});
    CHECK(walk<"$[*].a">(mixed, got).ec == errc::path_not_found);
    CHECK(got.empty());

    // The head of 70000 elements has five bytes, and two of the elements stand behind it.
    const bytes claim = the_first(5 + 2 * 2, encoded(texts(70000, "a")));
    const auto of_all = walk<"$[*]">(claim, got);
    CHECK(of_all.ec == errc::unexpected_end);
    CHECK(of_all.offset == claim.size());
    CHECK(got == texts{"a", "a"});
    CHECK(walk<"$[-3:]">(claim, got).ec == errc::unexpected_end);
    CHECK(got.empty());

    const bytes three = encoded(texts{"a", "b", "c"});
    int calls = 0;
    CHECK_THROWS_AS(std::ignore = at_path<"$[*]">(three,
                                                  [&](std::string_view) {
                                                      if (++calls == 2)
                                                          throw std::runtime_error("from the function");
                                                  }),
                    std::runtime_error);
    CHECK(calls == 2);
}
