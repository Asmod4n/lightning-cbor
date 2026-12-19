#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using texts = std::vector<std::string>;

template <class T> void append_the_item(std::vector<std::byte> &message, const T &item)
{
    cbor::structs::encode(message, item);
}

// The head of an array of `count` elements, as the encode of an array of that many empty texts starts. An
// array of up to 23 elements has a head of one byte, and one of 70000 elements a head of five bytes (RFC
// 8949, section 3).
std::vector<std::byte> the_head_of_an_array_of(std::size_t count)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, texts(count));
    const std::size_t size_of_the_head = count < 24 ? 1 : 5;
    encoded.resize(size_of_the_head);
    return encoded;
}

// The texts that a path with a selector gives to its function, and the result of the call.
template <cbor::path_expression path> struct selected {
    texts values;
    cbor::decode_result result{0, cbor::errc{}};
    template <class R> explicit selected(const R &encoded)
    {
        result = cbor::structs::at_path<path>(encoded, [this](const std::string &text) { values.push_back(text); });
    }
};

// The compiler runs a walk at compile time, so no cut of the bytes reads outside of them: each cut is an
// unexpected end, and the calls before the cut gave a prefix of the texts.
constexpr bool a_walk_gives_each_element_and_a_prefix_at_every_cut()
{
    const std::vector<texts> rows{{"a", "b"}, {"the item", "c"}, {"last", "d"}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, rows);
    const texts firsts{"a", "the item", "last"};
    for (std::size_t kept = 0; kept <= encoded.size(); ++kept) {
        texts got;
        auto r = cbor::structs::at_path<"$[*][0]">(std::span{encoded}.first(kept), [&](const std::string &text) { got.push_back(text); });
        if (kept == encoded.size() ? !r || got != firsts : r || r.ec != cbor::errc::unexpected_end)
            return false;
        if (got.size() > firsts.size() || !std::ranges::equal(got, std::span{firsts}.first(got.size())))
            return false;
    }
    return true;
}
static_assert(a_walk_gives_each_element_and_a_prefix_at_every_cut());

struct inner {
    int j;
    int k;
};

// A function object that counts its calls: the walk must leave it as it is after an error.
struct counts_the_texts {
    std::size_t calls = 0;
    void operator()(std::string_view) { ++calls; }
};

}

// RFC 9535 section 2.3.2.3, Table 6: for the value {"o": {"j": 1, "k": 2}, "a": [5, 3]} the query $.a[*]
// gives 5 and 3. The comment of at_path says that a wildcard on a map is an error in this library, where the
// table gives the member values for $[*] and $.o[*].
TEST_CASE("the wildcard gives the elements of an array of the example of RFC 9535 and refuses a map")
{
    // cbor::structs writes no array of numbers, so the value is put together from items that the library
    // encodes: the head of a map of two pairs, the key "o" with its map, the key "a", the head of an array of
    // two elements, and the two numbers.
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::map<std::string, std::string>{{"o", ""}, {"a", ""}});
    const std::size_t size_of_the_head_of_a_small_map = 1;
    encoded.resize(size_of_the_head_of_a_small_map);
    append_the_item(encoded, std::string{"o"});
    append_the_item(encoded, inner{1, 2});
    append_the_item(encoded, std::string{"a"});
    encoded.append_range(the_head_of_an_array_of(2));
    append_the_item(encoded, std::int64_t{5});
    append_the_item(encoded, std::int64_t{3});
    std::vector<std::int64_t> got;
    auto r = cbor::structs::at_path<"$.a[*]">(encoded, [&](std::int64_t number) { got.push_back(number); });
    REQUIRE(r);
    CHECK(got == std::vector<std::int64_t>{5, 3});
    got.clear();
    auto with_a_dot = cbor::structs::at_path<"$.a.*">(encoded, [&](std::int64_t number) { got.push_back(number); });
    REQUIRE(with_a_dot);
    CHECK(got == std::vector<std::int64_t>{5, 3});
    got.clear();
    auto on_the_root = cbor::structs::at_path<"$[*]">(encoded, [&](std::int64_t number) { got.push_back(number); });
    CHECK(on_the_root.ec == cbor::errc::incorrect_type);
    CHECK(on_the_root.offset == 0);
    auto on_a_member = cbor::structs::at_path<"$.o[*]">(encoded, [&](std::int64_t number) { got.push_back(number); });
    CHECK(on_a_member.ec == cbor::errc::incorrect_type);
    CHECK(got.empty());
}

// RFC 9535 section 2.3.4.3, Table 9: for ["a", "b", "c", "d", "e", "f", "g"] the query $[1:3] gives b and c,
// $[5:] gives f and g, and $[1:5:2] gives b and d. Section 2.3.4.2 gives the rest: a negative start or end
// counts from the end, a bound outside the array is the nearest bound of it, and a step of zero selects nothing.
TEST_CASE("the array slice selector gives the elements that RFC 9535 states")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, texts{"a", "b", "c", "d", "e", "f", "g"});
    CHECK(selected<"$[1:3]">{encoded}.values == texts{"b", "c"});
    CHECK(selected<"$[5:]">{encoded}.values == texts{"f", "g"});
    CHECK(selected<"$[1:5:2]">{encoded}.values == texts{"b", "d"});
    CHECK(selected<"$[:]">{encoded}.values == texts{"a", "b", "c", "d", "e", "f", "g"});
    CHECK(selected<"$[::3]">{encoded}.values == texts{"a", "d", "g"});
    CHECK(selected<"$[ 1 : 3 ]">{encoded}.values == texts{"b", "c"});
    CHECK(selected<"$[-2:]">{encoded}.values == texts{"f", "g"});
    CHECK(selected<"$[:-5]">{encoded}.values == texts{"a", "b"});
    CHECK(selected<"$[-100:2]">{encoded}.values == texts{"a", "b"});
    CHECK(selected<"$[5:100]">{encoded}.values == texts{"f", "g"});
    CHECK(selected<"$[2::100]">{encoded}.values == texts{"c"});
    CHECK(selected<"$[1:9007199254740991:9007199254740991]">{encoded}.values == texts{"b"});
    const selected<"$[1:5:0]"> with_no_step{encoded};
    CHECK(with_no_step.result.ec == cbor::errc{});
    CHECK(with_no_step.values.empty());
    CHECK(selected<"$[4:2]">{encoded}.values.empty());
    CHECK(selected<"$[9:]">{encoded}.values.empty());
    const selected<"$[1:3]"> of_the_slice{encoded};
    CHECK(of_the_slice.result.offset == 0);
}

// The declaration says: once for every item, in the order of the bytes; several selectors nest; an index of
// the call may stand beside a selector; after a success the offset is the place of the first array.
TEST_CASE("a walk nests selectors, takes an index of the call and gives a view")
{
    const std::vector<texts> rows{{"a", "b"}, {}, {"c", "d", "e"}};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, rows);
    CHECK(selected<"$[*][*]">{encoded}.values == texts{"a", "b", "c", "d", "e"});
    CHECK(selected<"$[*][1:]">{encoded}.values == texts{"b", "d", "e"});
    CHECK(selected<"$[::2][0]">{encoded}.values == texts{"a", "c"});
    texts of_the_last_row;
    auto r = cbor::structs::at_path<"$[{}][*]">(encoded, [&](const std::string &text) { of_the_last_row.push_back(text); }, -1);
    REQUIRE(r);
    CHECK(of_the_last_row == texts{"c", "d", "e"});
    std::vector<std::string_view> views;
    auto viewed = cbor::structs::at_path<"$[2][*]">(encoded, [&](std::string_view text) { views.push_back(text); });
    REQUIRE(viewed);
    REQUIRE(views.size() == 3);
    CHECK(views.front() == "c");
    const std::span<const std::byte> all{encoded};
    CHECK(static_cast<const void *>(views.front().data()) > static_cast<const void *>(all.data()));
    CHECK(static_cast<const void *>(views.back().data()) <= static_cast<const void *>(&all.back()));
    // The same walk from a view of the bytes gives views into the bytes that the view points at.
    std::vector<std::string_view> from_the_view;
    auto of_the_view = cbor::structs::at_path<"$[2][*]">(all, [&](std::string_view text) { from_the_view.push_back(text); });
    REQUIRE(of_the_view);
    CHECK(of_the_view.offset == viewed.offset);
    CHECK(from_the_view == views);
    CHECK(from_the_view.front().data() == views.front().data());
    std::vector<texts> whole_rows;
    auto of_rows = cbor::structs::at_path<"$[*]">(encoded, [&](const texts &row) { whole_rows.push_back(row); });
    REQUIRE(of_rows);
    // The one object of the leaf is filled again for each item: a shorter row after a longer one holds
    // nothing of the row before it.
    CHECK(whole_rows == rows);
    std::vector<std::byte> empty;
    cbor::structs::encode(empty, texts{});
    const selected<"$[*]"> of_nothing{empty};
    CHECK(of_nothing.result.ec == cbor::errc{});
    CHECK(of_nothing.values.empty());
}

// The declaration says: an element that does not hold the item that the rest of the path names gives no call
// and no error. Here the key is absent in the map of an element, absent two maps deep, and an inner array is
// too short; the element after it is still read from its right place.
TEST_CASE("an element that does not hold the item gives no call, and the walk goes on")
{
    std::vector<std::byte> of_maps;
    cbor::structs::encode(of_maps, std::vector<std::map<std::string, std::string>>{
                                       {{"a", "1"}, {"b", "first"}}, {{"a", "2"}}, {{"b", "third"}, {"c", "3"}}});
    CHECK(selected<"$[*].b">{of_maps}.values == texts{"first", "third"});
    std::vector<std::byte> two_deep;
    cbor::structs::encode(two_deep, std::vector<std::map<std::string, std::map<std::string, std::string>>>{
                                        {{"a", {{"c", "x"}}}, {"b", {{"c", "first"}, {"d", "y"}}}},
                                        {{"b", {{"d", "no c here"}}}, {"z", {{"c", "wrong map"}}}},
                                        {{"b", {{"c", "third"}}}}});
    CHECK(selected<"$[*].b.c">{two_deep}.values == texts{"first", "third"});
    std::vector<std::byte> of_rows;
    cbor::structs::encode(of_rows, std::vector<texts>{{"a", "first"}, {"b"}, {}, {"c", "fourth", "d"}});
    CHECK(selected<"$[*][1]">{of_rows}.values == texts{"first", "fourth"});
    CHECK(selected<"$[*][-3]">{of_rows}.values == texts{"c"});
    // Before the first selector the item must be there, because no array exists to walk without it.
    const selected<"$[9][*]"> outside{of_rows};
    CHECK(outside.result.ec == cbor::errc::path_not_found);
}

// The declaration says: an item of another kind than the path states is an error, and the call ends there
// after the calls for the items before it. The function object of the caller keeps its state.
TEST_CASE("an item of another kind ends the walk with its place, after the calls before it")
{
    std::vector<std::byte> message = the_head_of_an_array_of(4);
    append_the_item(message, texts{"a"});
    append_the_item(message, texts{"b"});
    const std::size_t place_of_the_wrong_element = message.size();
    append_the_item(message, std::vector<texts>{{"no text"}});
    append_the_item(message, texts{"d"});
    counts_the_texts counter;
    auto r = cbor::structs::at_path<"$[*][0]">(message, counter);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_wrong_element + 1);
    CHECK(counter.calls == 2);
    // A name on an element that is an array is an error too.
    counts_the_texts by_name;
    auto named = cbor::structs::at_path<"$[*].a">(message, by_name);
    CHECK_FALSE(named);
    CHECK(by_name.calls == 0);
}

// A count that claims more elements than the bytes hold: the walk gives the elements that are there and then
// the end of the bytes. No count reserves anything.
TEST_CASE("a count that claims more elements than the bytes hold ends the walk at the end of the bytes")
{
    std::vector<std::byte> message = the_head_of_an_array_of(70000);
    append_the_item(message, std::string{"a"});
    append_the_item(message, std::string{"b"});
    const selected<"$[*]"> of_all{message};
    CHECK(of_all.result.ec == cbor::errc::unexpected_end);
    CHECK(of_all.result.offset == message.size());
    CHECK(of_all.values == texts{"a", "b"});
    const selected<"$[-3:]"> from_the_end{message};
    CHECK(from_the_end.result.ec == cbor::errc::unexpected_end);
    CHECK(from_the_end.values.empty());
    // Inside an element that the walk passes, the same holds.
    std::vector<std::byte> nested = the_head_of_an_array_of(2);
    nested.append_range(message);
    const selected<"$[1:]"> behind_the_cut{nested};
    CHECK(behind_the_cut.result.ec == cbor::errc::unexpected_end);
}

// A map with one key two times is well-formed (RFC 8949, section 5.6). A name takes the first pair, and the
// walk passes the second pair as an item behind it, so the next element is read from its right place.
TEST_CASE("a repeated key in one element does not move the walk off the next element")
{
    std::vector<std::byte> one_map;
    cbor::structs::encode(one_map, std::map<std::string, std::string>{{"a", ""}, {"b", ""}});
    const std::size_t size_of_the_head_of_a_small_map = 1;
    one_map.resize(size_of_the_head_of_a_small_map);
    std::vector<std::byte> message = the_head_of_an_array_of(2);
    message.append_range(one_map);
    append_the_item(message, std::string{"a"});
    append_the_item(message, std::string{"first"});
    append_the_item(message, std::string{"a"});
    append_the_item(message, std::string{"second"});
    append_the_item(message, std::map<std::string, std::string>{{"a", "of the next element"}});
    CHECK(selected<"$[*].a">{message}.values == texts{"first", "of the next element"});
}

// Elements that the walk passes may nest deep, and tags may stand before the array.
TEST_CASE("the walk passes nested elements and tags before the array")
{
    using deep = std::vector<std::vector<std::vector<texts>>>;
    std::vector<std::byte> message = the_head_of_an_array_of(3);
    append_the_item(message, deep{{{{"x", "y"}, {}}, {{"z"}}}, {}});
    append_the_item(message, std::string{"the item"});
    append_the_item(message, deep{{{{"behind"}}}});
    CHECK(selected<"$[1:2]">{message}.values == texts{"the item"});
    std::vector<std::byte> tagged;
    cbor::structs::encode(tagged, cbor::tagged_item<cbor::tagged_item<texts, 70000>, 1234>{{{"a", "b"}}});
    CHECK(selected<"$[*]">{tagged}.values == texts{"a", "b"});
}

// What the function throws reaches the caller of at_path.
TEST_CASE("an exception of the function leaves the walk")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, texts{"a", "b", "c"});
    std::size_t calls = 0;
    const auto throws_at_the_second = [&](std::string_view) {
        if (++calls == 2)
            throw std::runtime_error("from the function");
    };
    CHECK_THROWS_AS(static_cast<void>(cbor::structs::at_path<"$[*]">(encoded, throws_at_the_second)), std::runtime_error);
    CHECK(calls == 2);
}
