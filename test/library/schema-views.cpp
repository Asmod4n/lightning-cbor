// cbor::schema::array_view, set_view and map_view give the place of each element in the message, and decode
// reads an element from there. The container of the standard library writes the message, and the read must
// give the elements that the container has.
#include "ways.hpp"

#include <deque>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace
{

using cbor::errc;
using cbor::schema::array_view;
using cbor::schema::map_view;
using cbor::schema::set_view;
using ways::bytes;
using ways::schema_message;

struct point {
    std::int32_t x = 0;
    float y = 0;
    auto operator<=>(const point &) const = default;
};
struct route {
    std::string name;
    std::vector<point> points;
    std::vector<std::string> places;
};
// The same message, read with no copy of the arrays.
struct viewed_route {
    std::string_view name;
    array_view<point> points;
    array_view<std::string_view> places;
};

template <class View> using struct_with = decltype(ways::in_a_struct(View{}));

constexpr auto are_the_same = [](const auto &a, const auto &b) {
    if constexpr (requires { a.first; })
        return a.first == b.first && a.second == b.second;
    else
        return a == b;
};

template <class T> cbor::decode_result read_each_way(const bytes &message, T &value, bool is_checked)
{
    return is_checked ? cbor::schema::decode(message, value)
                      : cbor::schema::unverified_decode(message, value);
}

// Reads each element of the view into an E. It ends at the first error and gives it.
template <class E, class View>
cbor::decode_result read_the_elements(const View &view, std::vector<E> &elements, bool is_checked = false)
{
    elements.clear();
    for (const auto &element : view) {
        E value{};
        if constexpr (std::same_as<E, std::remove_cvref_t<decltype(element)>>) {
            value = element;
        } else {
            const cbor::decode_result r = is_checked ? cbor::schema::decode(element, value)
                                                     : cbor::schema::unverified_decode(element, value);
            if (!r)
                return r;
        }
        elements.push_back(value);
    }
    return {0, errc{}};
}

// Both reads give the elements and the end of the item. A message that ends too early is refused by both.
template <class View, class E, class Container> void the_view_gives_the_elements(const Container &container)
{
    const bytes message = schema_message(container);
    for (const bool is_checked : {true, false}) {
        CAPTURE(is_checked);
        struct_with<View> read{};
        const cbor::decode_result r = read_each_way(message, read, is_checked);
        REQUIRE(r);
        CHECK(r.offset == message.size());
        CHECK(read.text == "text");
        CHECK(read.after == 3);
        CHECK(read.item.size() == container.size());
        std::vector<E> elements;
        const cbor::decode_result of_the_elements = read_the_elements(read.item, elements, is_checked);
        CHECK(of_the_elements);
        CHECK(std::ranges::equal(elements, container, are_the_same));
        CHECK_THROWS_AS(std::ignore = read.item[container.size()], std::invalid_argument);
        CHECK_THROWS_AS(std::ignore = read.item[std::numeric_limits<std::size_t>::max()],
                        std::invalid_argument);
        for (std::size_t count = 0; count < message.size(); ++count) {
            CAPTURE(count);
            const bytes cut = ways::the_first(count, message);
            CHECK(read_each_way(cut, read, is_checked).ec == errc::unexpected_end);
            CHECK(read.item.empty());
        }
    }
}

} // namespace

CBOR_DEFINE_TYPE(point, 2101);
CBOR_DEFINE_TYPE(route, 2102);
CBOR_DEFINE_TYPE(viewed_route, 2102);

TEST_CASE("a view gives the elements of the container that wrote the message")
{
    using texts = std::vector<std::string>;
    using text = std::string_view;
    the_view_gives_the_elements<array_view<point>, point>(std::vector<point>{{1, 0.5F}, {-2, 1.5F}});
    the_view_gives_the_elements<array_view<point>, point>(std::deque<point>{{1, 0.5F}});
    the_view_gives_the_elements<array_view<point>, point>(std::vector<point>{});
    the_view_gives_the_elements<array_view<std::uint16_t>, std::uint16_t>(
        std::vector<std::uint16_t>{1, 258, 65535});
    the_view_gives_the_elements<array_view<double>, double>(std::vector<double>{0.1, -2.5});
    the_view_gives_the_elements<array_view<text>, text>(texts{"a", "", "a longer text"});
    the_view_gives_the_elements<array_view<std::string>, std::string>(std::list<std::string>{"a", "bc"});
    the_view_gives_the_elements<array_view<text>, text>(texts{});
    the_view_gives_the_elements<array_view<std::optional<text>>, std::optional<text>>(
        std::vector<std::optional<std::string>>{"a", std::nullopt});

    the_view_gives_the_elements<set_view<std::uint32_t>, std::uint32_t>(std::set<std::uint32_t>{3, 1, 2});
    the_view_gives_the_elements<set_view<text>, text>(std::set<std::string>{"b", "aa"});
    the_view_gives_the_elements<set_view<std::uint32_t>, std::uint32_t>(
        std::unordered_set<std::uint32_t>{3, 1, 2});

    the_view_gives_the_elements<map_view<std::uint8_t, point>, std::pair<std::uint8_t, point>>(
        std::map<std::uint8_t, point>{{1, {2, 3}}, {4, {}}});
    the_view_gives_the_elements<map_view<text, std::uint32_t>, std::pair<text, std::uint32_t>>(
        std::map<std::string, std::uint32_t>{{"b", 1}, {"aa", 2}});
    the_view_gives_the_elements<map_view<std::uint32_t, text>, std::pair<std::uint32_t, text>>(
        std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {1, "one"}});
}

// An algorithm of the standard library finds a key: the view is a random access range, and the projection
// reads the key.
TEST_CASE("a key is found in a view of a map")
{
    const std::map<std::string, std::uint32_t> prices{{"apple", 3}, {"pear", 5}, {"plum", 2}};
    const bytes message = schema_message(prices);
    struct_with<map_view<std::string_view, std::uint32_t>> read{};
    REQUIRE(cbor::schema::unverified_decode(message, read));
    std::pair<std::string_view, std::uint32_t> found;
    const auto key_of = [&](const auto &entry) {
        const cbor::decode_result r = cbor::schema::unverified_decode(entry, found);
        return r ? found.first : std::string_view{};
    };
    const std::string_view pear = "pear";
    const auto place = std::ranges::lower_bound(read.item, pear, std::ranges::less{}, key_of);
    REQUIRE(place != read.item.end());
    REQUIRE(cbor::schema::unverified_decode(*place, found));
    CHECK(found.first == pear);
    CHECK(found.second == 5);
}

// A view stands inside the elements of a view: an element is read with its own views.
TEST_CASE("a view of structs that hold views")
{
    const std::vector<route> routes{
        {"north", {{1, 2}, {3, 4}}, {"a", "bc"}}, {"empty", {}, {}}, {"south", {{5, 6}}, {"d"}}};
    const bytes message = schema_message(routes);
    struct_with<array_view<viewed_route>> read{};
    for (const bool is_checked : {true, false}) {
        const cbor::decode_result r = read_each_way(message, read, is_checked);
        REQUIRE(r);
        std::vector<viewed_route> elements;
        const cbor::decode_result of_the_elements = read_the_elements(read.item, elements, is_checked);
        REQUIRE(of_the_elements);
        CHECK(std::ranges::equal(elements, routes, [](const viewed_route &a, const route &b) {
            std::vector<point> points;
            std::vector<std::string_view> places;
            const cbor::decode_result of_the_points = read_the_elements(a.points, points);
            const cbor::decode_result of_the_places = read_the_elements(a.places, places);
            return of_the_points && of_the_places && a.name == b.name && points == b.points &&
                   std::ranges::equal(places, b.places);
        }));
    }
}

// The checked read finds each fault, at the place where the std::vector finds it.
TEST_CASE("decode of a view refuses the messages that decode of a vector refuses")
{
    const auto gives_the_same = [](const auto &container, auto view) {
        const bytes message = schema_message(container);
        const bytes of_true = ways::encoded(true);
        for (std::size_t place = 0; place < message.size(); ++place) {
            CAPTURE(place);
            const bytes wrong = ways::changed(message, place, of_true);
            auto copied = ways::in_a_struct(container);
            struct_with<decltype(view)> viewed{};
            const cbor::decode_result expected = cbor::schema::decode(wrong, copied);
            const cbor::decode_result found = cbor::schema::decode(wrong, viewed);
            CHECK(found.ec == expected.ec);
            CHECK(found.offset == expected.offset);
        }
    };
    gives_the_same(std::vector<point>{{1, 2}, {3, 4}}, array_view<point>{});
    gives_the_same(std::vector<std::uint16_t>{1, 2, 3}, array_view<std::uint16_t>{});
    gives_the_same(std::vector<std::string>{"a", "bc"}, array_view<std::string_view>{});
    gives_the_same(std::set<std::string>{"a", "bc"}, set_view<std::string_view>{});
}

// The unverified read of the message does not look at the elements, so an error comes from the read of the
// element. All reads together refuse the messages that the std::vector refuses. Nothing throws, because the
// fault is on the wire, and nothing reads outside the message, which the sanitizers check.
TEST_CASE("the unverified reads of a view refuse the messages that unverified_decode of a vector refuses")
{
    const std::vector<route> routes{{"north", {{1, 2}}, {"a", "bc"}}, {"south", {{5, 6}}, {"d", "ef"}}};
    const bytes message = schema_message(routes);
    const auto read_all = [](const bytes &from) {
        struct_with<array_view<viewed_route>> read{};
        const cbor::decode_result r = cbor::schema::unverified_decode(from, read);
        if (!r)
            return r;
        std::vector<viewed_route> elements;
        const cbor::decode_result of_the_routes = read_the_elements(read.item, elements);
        if (!of_the_routes)
            return of_the_routes;
        for (const viewed_route &one : elements) {
            std::vector<std::string_view> places;
            const cbor::decode_result of_the_places = read_the_elements(one.places, places);
            if (!of_the_places)
                return of_the_places;
        }
        return r;
    };
    std::size_t count_of_the_refused = 0;
    for (std::size_t place = 0; place < message.size(); ++place) {
        for (const std::byte other : {std::byte{0x00}, std::byte{0x01}, std::byte{0x05}, std::byte{0x10},
                                      std::byte{0x7f}, std::byte{0xff}}) {
            CAPTURE(place);
            const bytes wrong = ways::changed(message, place, bytes{other});
            auto copied = ways::in_a_struct(routes);
            const cbor::decode_result expected = cbor::schema::unverified_decode(wrong, copied);
            const cbor::decode_result found = read_all(wrong);
            CHECK(static_cast<bool>(found) == static_cast<bool>(expected));
            CHECK(found.offset <= wrong.size());
            count_of_the_refused += found ? 0U : 1U;
        }
    }
    CHECK(count_of_the_refused > 0);
}

// The place of an error in an element counts from the start of the whole message, and the value is empty
// then.
TEST_CASE("the read of a broken element names its place in the message")
{
    const std::vector<std::string> texts{"first", "second", "third"};
    const bytes message = schema_message(texts);
    const auto text = std::ranges::search(message, std::string_view{"second"}, {},
                                          [](std::byte one) { return static_cast<char>(one); });
    REQUIRE(!text.empty());
    // The count of the bytes of "second" stands in the byte before it. One byte less ends the text too early.
    const auto end_of_the_text = static_cast<std::size_t>(text.end() - message.begin());
    const std::size_t place = end_of_the_text - std::string_view{"second"}.size() - 1;
    const bytes wrong = ways::changed(message, place, bytes{std::byte{5}});
    struct_with<array_view<std::string_view>> read{};
    REQUIRE(cbor::schema::unverified_decode(wrong, read));
    std::string_view value;
    CHECK(cbor::schema::unverified_decode(read.item[0], value));
    CHECK(value == "first");
    const cbor::decode_result r = cbor::schema::unverified_decode(read.item[1], value);
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.offset == end_of_the_text - 1);
    CHECK(value.empty());
    CHECK(cbor::schema::unverified_decode(read.item[2], value));
    CHECK(value == "third");
}
