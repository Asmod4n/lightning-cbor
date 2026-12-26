// A path of cbor::structs::at_path is a query of RFC 9535. It takes one item, several items with one path for
// each, or every item that a wildcard or a slice selects.
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using cbor::errc;
using cbor::structs::at_path;
using ways::bytes;
using ways::encoded;
using ways::the_first;
using texts = std::vector<std::string>;
using map_of_texts = std::map<std::string, std::string>;
using map_of_numbers = std::map<std::int32_t, std::string>;

// The path gives the value at its place: alone, in a std::optional, and beside a path to an item that is not
// there. A cut gives the whole value, or it is the end of the bytes and the value is empty.
template <cbor::path_expression path, class T, class... Index>
constexpr bool gives(const bytes &item, const T &value, std::size_t place, Index... index)
{
    T read{};
    const auto r = at_path<path>(item, read, index...);
    std::optional<T> maybe;
    const auto in_an_optional = at_path<path>(item, maybe, index...);
    if (!r || r.offset != place || read != value || !in_an_optional || in_an_optional.offset != place ||
        maybe != value)
        return false;
    if constexpr (sizeof...(index) == 0) {
        read = T{};
        std::optional<int> absent = 1;
        const auto beside_another = at_path<path, "$.absent">(item, read, absent);
        if (!beside_another || beside_another.offset != place || read != value || absent)
            return false;
    }
    const std::size_t end = place + encoded(value).size();
    for (std::size_t count = 0; count <= item.size(); ++count) {
        read = value;
        const auto of_the_cut = at_path<path>(the_first(count, item), read, index...);
        if (count >= end ? !of_the_cut || read != value
                         : of_the_cut || of_the_cut.ec != errc::unexpected_end || read != T{})
            return false;
    }
    return true;
}

// The path gives the error at its place, and the value is empty. A std::optional takes an item that is not
// there.
template <cbor::path_expression path, class T, class... Index>
bool fails(const bytes &item, const T &before, errc code, std::size_t place, Index... index)
{
    T read = before;
    const auto r = at_path<path>(item, read, index...);
    std::optional<T> maybe = before;
    const auto in_an_optional = at_path<path>(item, maybe, index...);
    bool is_refused = !r && r.ec == code && r.offset == place && read == T{} && !maybe.has_value();
    is_refused = is_refused && in_an_optional.ec == (code == errc::path_not_found ? errc{} : code);
    if constexpr (sizeof...(index) == 0) {
        read = before;
        std::optional<int> absent = 1;
        const auto beside_another = at_path<path, "$.absent">(item, read, absent);
        is_refused = is_refused && beside_another.ec == code && beside_another.offset == place &&
                     read == T{} && !absent;
    }
    return is_refused;
}

// The texts that a path with a wildcard or a slice gives to its function, as owners and as views.
template <cbor::path_expression path> constexpr cbor::decode_result walk(const bytes &item, texts &got)
{
    got.clear();
    return at_path<path>(item, [&got](const std::string &text) { got.push_back(text); });
}
// At every cut the calls before the end of the bytes gave the first of the texts.
template <cbor::path_expression path>
constexpr bool selects(const bytes &item, const texts &expected, std::size_t place = 0)
{
    texts got;
    const auto r = walk<path>(item, got);
    if (!r || r.offset != place || got != expected)
        return false;
    for (std::size_t count = 1; count < item.size(); ++count) {
        const auto of_the_cut = walk<path>(the_first(count, item), got);
        if (of_the_cut ? got != expected
                       : of_the_cut.ec != errc::unexpected_end || !std::ranges::starts_with(expected, got))
            return false;
    }
    return true;
}

static_assert(gives<"$[1][0]">(encoded(std::vector<texts>{{"a", "b"}, {"c", "d"}}), std::string{"c"}, 7));
static_assert(selects<"$[*][0]">(encoded(std::vector<texts>{{"a", "b"}, {"c"}}), {"a", "c"}));

struct numbers_by_name {
    std::map<std::string, int> o;
    std::tuple<int, int> a;
};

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

TEST_CASE("a wildcard and a slice select the elements that RFC 9535 states")
{
    // Section 2.3.4.3, Table 9, and the rules of section 2.3.4.2: a negative bound counts from the end, a
    // bound outside of the array is its nearest bound, and a step of 0 selects nothing.
    const bytes letters = encoded(texts{"a", "b", "c", "d", "e", "f", "g"});
    CHECK(selects<"$[1:3]">(letters, {"b", "c"}));
    CHECK(selects<"$[5:]">(letters, {"f", "g"}));
    CHECK(selects<"$[1:5:2]">(letters, {"b", "d"}));
    CHECK(selects<"$[:]">(letters, {"a", "b", "c", "d", "e", "f", "g"}));
    CHECK(selects<"$[ ::3 ]">(letters, {"a", "d", "g"}));
    CHECK(selects<"$[-2:]">(letters, {"f", "g"}));
    CHECK(selects<"$[:-5]">(letters, {"a", "b"}));
    CHECK(selects<"$[-100:2]">(letters, {"a", "b"}));
    CHECK(selects<"$[5:100]">(letters, {"f", "g"}));
    CHECK(selects<"$[1:9007199254740991:9007199254740991]">(letters, {"b"}));
    CHECK(selects<"$[1:5:0]">(letters, {}));
    CHECK(selects<"$[4:2]">(letters, {}));
    CHECK(selects<"$[9:]">(letters, {}));
    CHECK(selects<"$[*]">(encoded(texts{}), {}));

    // Section 2.3.2.3, Table 6: $.a[*] gives 5 and 3. This library selects no members of a map, so $[*] is an
    // error.
    const bytes table_6 = encoded(numbers_by_name{{{"j", 1}, {"k", 2}}, {5, 3}});
    std::vector<int> numbers;
    const auto add = [&](int number) { numbers.push_back(number); };
    CHECK(at_path<"$.a[*]">(table_6, add));
    CHECK(at_path<"$.a.*">(table_6, add));
    CHECK(numbers == std::vector<int>{5, 3, 5, 3});
    CHECK(at_path<"$[*]">(table_6, add).ec == errc::incorrect_type);
    CHECK(at_path<"$.o[*]">(table_6, add).ec == errc::incorrect_type);
    CHECK(numbers.size() == 4);
}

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

namespace
{

struct author {
    std::string name;
    std::map<std::string, std::int32_t> counts;
};
struct post {
    std::string text;
    author user;
    std::optional<std::string> lang;
    std::uint32_t likes;
};
struct feed {
    std::string title;
    std::vector<post> posts;
    std::map<std::int32_t, std::string> by_number;
    std::uint64_t id;
};

bytes a_feed()
{
    return encoded(feed{"a title",
                        {{"first", {"Ann", {{"a", -1}, {"b", 70000}}}, "en", 10},
                         {"second", {"Bob", {{"a", 2}}}, std::nullopt, 20},
                         {"third", {"Cy", {{"a", 3}}}, "ja", 30}},
                        {{-3, "minus three"}, {1, "one"}},
                        505874924095815700ULL});
}

// The message with one changed bit, for each bit, and each cut of the message.
template <class Check> void for_every_changed_bit_and_every_cut(const bytes &whole, const Check &check)
{
    constexpr unsigned bits_of_a_byte = 8;
    for (std::size_t at = 0; at < whole.size(); ++at) {
        check(the_first(at, whole));
        for (unsigned bit = 0; bit < bits_of_a_byte; ++bit) {
            bytes changed = whole;
            changed[at] ^= std::byte{static_cast<unsigned char>(1U << bit)};
            check(changed);
        }
    }
}

// Several paths in one call give what one call for each path gives. The first error ends the reads and
// empties each value.
template <class... T> struct values_of {
    template <cbor::path_expression... paths> static void are_the_values_of_single_paths(const bytes &item)
    {
        std::tuple<T...> several, single;
        const auto of_several =
            std::apply([&](T &...value) { return at_path<paths...>(item, value...); }, several);
        const auto of_single = std::apply(
            [&](T &...value) {
                std::optional<cbor::decode_result> first, error;
                const auto keep = [&](const cbor::decode_result &r) {
                    if (!first)
                        first = r;
                    if (!r)
                        error = r;
                    return static_cast<bool>(r);
                };
                static_cast<void>((keep(at_path<paths>(item, value)) && ...));
                return error ? *error : *first;
            },
            single);
        if (!of_single)
            single = {};
        CHECK(of_several.ec == of_single.ec);
        CHECK(of_several.offset == of_single.offset);
        CHECK(several == single);
    }
};

// What the function of a walk gets for one post.
using fields_of_a_post = std::tuple<std::string, std::string, std::optional<std::string>, std::uint32_t>;
cbor::decode_result walk_the_posts(const bytes &item, std::vector<fields_of_a_post> &calls)
{
    return at_path<"$.posts[*]", "$.text", "$.user.name", "$.lang", "$.likes">(
        item, [&](const std::string &text, std::string_view name, const std::optional<std::string> &lang,
                  std::uint32_t likes) { calls.emplace_back(text, name, lang, likes); });
}

} // namespace

TEST_CASE("several paths in one call give what each path gives alone")
{
    const bytes item = a_feed();
    std::string title, name;
    std::int32_t count = 0;
    std::uint64_t id = 0;
    std::optional<std::string> nothing = "before", lang;
    CHECK(at_path<"$.title", "$.id", "$.posts[0].user.counts.b", "$['posts'][-1]['user']['name']",
                  "$.nothing", "$.posts[0].lang">(item, title, id, count, name, nothing, lang));
    CHECK(std::tuple{title, id, count, name, nothing, lang} ==
          std::tuple{std::string{"a title"}, 505874924095815700ULL, 70000, std::string{"Cy"},
                     std::optional<std::string>{}, std::optional<std::string>{"en"}});
    using text = std::string;
    using maybe = std::optional<std::string>;
    const auto check = [](const bytes &changed) {
        values_of<text, text, std::uint32_t, text, std::int32_t, text, text, maybe, maybe, std::uint64_t>::
            are_the_values_of_single_paths<"$.title", "$.posts[1].text", "$.posts[1].likes",
                                           "$.posts[-1].text", "$.posts[0].user.counts.b", "$.by_number[1]",
                                           "$.by_number[-3]", "$.posts[1].lang", "$.posts[9].text", "$.id">(
                changed);
    };
    check(item);
    for_every_changed_bit_and_every_cut(item, check);
    values_of<text, text>::are_the_values_of_single_paths<"$.title", "$.nothing">(item);
    values_of<text, maybe>::are_the_values_of_single_paths<"$.title", "$.id.name">(item);
    values_of<text, maybe>::are_the_values_of_single_paths<"$.title", "$.posts.name">(item);
    values_of<maybe, text>::are_the_values_of_single_paths<"$.nothing", "$.title">(item);
    // One changed bit makes the two keys equal. The path takes the first of them.
    for_every_changed_bit_and_every_cut(
        encoded(map_of_texts{{"a", "x"}, {"c", "y"}}), [](const bytes &changed) {
            values_of<maybe, maybe>::are_the_values_of_single_paths<"$.a", "$.c">(changed);
        });
    // The input ends inside a key that is passed, inside an element that is passed and behind a count.
    const bytes with_a_byte_string = encoded(std::map<bytes, std::uint8_t>{{bytes(6), std::uint8_t{1}}});
    const bytes hundred = encoded(texts(100, "x"));
    for (std::size_t size = 1; size < hundred.size(); ++size) {
        if (size < with_a_byte_string.size())
            values_of<maybe, maybe>::are_the_values_of_single_paths<"$.a", "$.b">(
                the_first(size, with_a_byte_string));
        values_of<text, text>::are_the_values_of_single_paths<"$[50]", "$[1]">(the_first(size, hundred));
        values_of<text, maybe>::are_the_values_of_single_paths<"$[1]", "$[200]">(the_first(size, hundred));
    }

    // The read ends at the end of the last item that a path names.
    const bytes three = encoded(texts{"x", "yy", "zzz"});
    values_of<text, text>::are_the_values_of_single_paths<"$[1]", "$[0]">(the_first(1 + 2 + 3, three));
    CHECK(gives<"$[2]">(three, text{"zzz"}, 6));
    static_assert([] {
        text a, b;
        return ways::is_a_success(at_path<"$[1]", "$[0]">(encoded(texts{"x", "y"}), a, b)) && a == "y" &&
               b == "x";
    }());
}

TEST_CASE("a call with many paths and a call with views")
{
    std::map<std::string, std::uint32_t> written;
    for (std::uint32_t i = 0; i < 16; ++i)
        written.emplace(std::string(1, static_cast<char>('a' + i)), i * 3);
    std::array<std::uint32_t, 16> read{};
    const bytes letters = encoded(written);
    const auto reads = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return at_path<"$.a", "$.b", "$.c", "$.d", "$.e", "$.f", "$.g", "$.h", "$.i", "$.j", "$.k", "$.l",
                       "$.m", "$.n", "$.o", "$.p">(letters, read[I]...);
    };
    REQUIRE(reads(std::make_index_sequence<16>{}));
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(read[i] == i * 3);

    const bytes item = a_feed();
    const std::span<const std::byte> view{item};
    const auto points_into_the_item = [&](std::string_view text) {
        const auto of_the_text = std::as_bytes(std::span{text});
        return !text.empty() && std::ranges::search(view, of_the_text).data() <= of_the_text.data() &&
               std::to_address(of_the_text.end()) <= std::to_address(view.end());
    };
    std::string_view title;
    std::optional<std::string_view> text;
    REQUIRE(at_path<"$.title", "$.posts[1].text">(view, title, text));
    CHECK(points_into_the_item(title));
    REQUIRE(at_path<"$.title", "$.posts[1].text">(item, title, text));
    CHECK(title == "a title");
    CHECK(text == "second");
    CHECK(points_into_the_item(title));
    CHECK(points_into_the_item(*text));
    std::string all;
    REQUIRE(at_path<"$.posts[*]", "$.text", "$.user.name">(
        view, [&](std::string_view of_the_post, std::string_view name) {
            CHECK(points_into_the_item(of_the_post));
            CHECK(points_into_the_item(name));
            all.append(of_the_post).append(name);
        }));
    CHECK(all == "firstAnnsecondBobthirdCy");
    REQUIRE(at_path<"$.posts[*].text">(view, [&](std::string_view of_the_post) {
        CHECK(points_into_the_item(of_the_post));
        all.append(of_the_post);
    }));
    CHECK(all == "firstAnnsecondBobthirdCyfirstsecondthird");
}

// The first path selects the items, and the function gets the items that the further paths name inside each
// of them.
TEST_CASE("a walk with several paths gives the fields of each selected item")
{
    const bytes item = a_feed();
    std::vector<fields_of_a_post> calls;
    texts got;
    const auto whole = walk_the_posts(item, calls);
    CHECK(whole);
    CHECK(whole.offset == walk<"$.posts[*].text">(item, got).offset);
    CHECK(calls == std::vector<fields_of_a_post>{{"first", "Ann", "en", 10},
                                                 {"second", "Bob", std::nullopt, 20},
                                                 {"third", "Cy", "ja", 30}});

    got.clear();
    const bytes two_feeds = encoded(
        std::tuple<int, feed>{1, {"", {{"a", {}, {}, 1}, {"b", {}, {}, 2}, {"c", {}, {}, 3}}, {}, 0}});
    CHECK(at_path<"$[{}].posts[1:]", "$.text", "$.likes">(
        two_feeds,
        [&](const std::string &text, std::uint32_t likes) { got.push_back(text + std::to_string(likes)); },
        1));
    CHECK(got == texts{"b2", "c3"});

    // The second post has no language, and a number is no text.
    got.clear();
    const auto missing = at_path<"$.posts[*]", "$.text", "$.lang">(
        item, [&](const std::string &text, const std::string &) { got.push_back(text); });
    std::string alone;
    CHECK(missing.ec == errc::path_not_found);
    CHECK(missing.offset == at_path<"$.posts[1].lang">(item, alone).offset);
    CHECK(got == texts{"first"});
    const auto of_another_type = at_path<"$.posts[*]", "$.text", "$.likes">(
        item, [&](const std::string &text, const std::string &) { got.push_back(text); });
    CHECK(of_another_type.ec == errc::incorrect_type);
    CHECK(of_another_type.offset == at_path<"$.posts[0].likes">(item, alone).offset);
    CHECK(got.size() == 1);

    // The declaration says that the function gets the fields of an item that is whole, so each path alone
    // gives them too.
    for_every_changed_bit_and_every_cut(item, [](const bytes &changed) {
        std::vector<fields_of_a_post> of_the_changed;
        if (changed.size() < 100)
            CHECK_FALSE(walk_the_posts(changed, of_the_changed));
        else
            std::ignore = walk_the_posts(changed, of_the_changed);
        for (std::size_t i = 0; i < of_the_changed.size(); ++i) {
            auto [text, name, lang, likes] = fields_of_a_post{};
            CHECK(at_path<"$.posts[{}].text">(changed, text, i));
            CHECK(at_path<"$.posts[{}].user.name">(changed, name, i));
            CHECK(at_path<"$.posts[{}].lang">(changed, lang, i));
            CHECK(at_path<"$.posts[{}].likes">(changed, likes, i));
            CHECK(of_the_changed[i] == fields_of_a_post{text, name, lang, likes});
        }
    });
}
