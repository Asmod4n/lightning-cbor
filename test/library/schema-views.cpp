// cbor::schema::array_view, set_view and map_view read an element where it lies in the message. The container
// of the standard library writes the message, and the view must give the elements that the container has.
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

// Both reads give the elements and the end of the item. A message that ends too early is refused by both.
template <class View, class Container> void the_view_gives_the_elements(const Container &container)
{
    const bytes message = schema_message(container);
    const auto each_way = [](const bytes &from, auto &value, bool is_checked) {
        return is_checked ? cbor::schema::decode(from, value) : cbor::schema::unverified_decode(from, value);
    };
    for (const bool is_checked : {true, false}) {
        CAPTURE(is_checked);
        struct_with<View> read{};
        const cbor::decode_result r = each_way(message, read, is_checked);
        REQUIRE(r);
        CHECK(r.offset == message.size());
        CHECK(read.text == "text");
        CHECK(read.after == 3);
        CHECK(read.item.size() == container.size());
        CHECK(std::ranges::equal(read.item, container, are_the_same));
        CHECK_THROWS_AS(std::ignore = read.item[container.size()], std::invalid_argument);
        CHECK_THROWS_AS(std::ignore = read.item[std::numeric_limits<std::size_t>::max()],
                        std::invalid_argument);
        for (std::size_t count = 0; count < message.size(); ++count) {
            CAPTURE(count);
            const bytes cut = ways::the_first(count, message);
            CHECK(each_way(cut, read, is_checked).ec == errc::unexpected_end);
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
    the_view_gives_the_elements<array_view<point>>(std::vector<point>{{1, 0.5F}, {-2, 1.5F}});
    the_view_gives_the_elements<array_view<point>>(std::deque<point>{{1, 0.5F}});
    the_view_gives_the_elements<array_view<point>>(std::vector<point>{});
    the_view_gives_the_elements<array_view<std::uint16_t>>(std::vector<std::uint16_t>{1, 258, 65535});
    the_view_gives_the_elements<array_view<double>>(std::vector<double>{0.1, -2.5});
    the_view_gives_the_elements<array_view<std::string_view>>(texts{"a", "", "a longer text"});
    the_view_gives_the_elements<array_view<std::string>>(std::list<std::string>{"a", "bc"});
    the_view_gives_the_elements<array_view<std::string_view>>(texts{});
    the_view_gives_the_elements<array_view<std::optional<std::string_view>>>(
        std::vector<std::optional<std::string>>{"a", std::nullopt});

    the_view_gives_the_elements<set_view<std::uint32_t>>(std::set<std::uint32_t>{3, 1, 2});
    the_view_gives_the_elements<set_view<std::string_view>>(std::set<std::string>{"b", "aa"});
    the_view_gives_the_elements<set_view<std::uint32_t>>(std::unordered_set<std::uint32_t>{3, 1, 2});

    the_view_gives_the_elements<map_view<std::uint8_t, point>>(
        std::map<std::uint8_t, point>{{1, {2, 3}}, {4, {}}});
    the_view_gives_the_elements<map_view<std::string_view, std::uint32_t>>(
        std::map<std::string, std::uint32_t>{{"b", 1}, {"aa", 2}});
    the_view_gives_the_elements<map_view<std::uint32_t, std::string_view>>(
        std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {1, "one"}});
}

// The algorithms of the standard library find a key: the view is a random access range.
TEST_CASE("a key is found in a view of a map")
{
    using pair = std::pair<std::string_view, std::uint32_t>;
    const std::map<std::string, std::uint32_t> prices{{"apple", 3}, {"pear", 5}, {"plum", 2}};
    const bytes message = schema_message(prices);
    struct_with<map_view<std::string_view, std::uint32_t>> read{};
    REQUIRE(cbor::schema::unverified_decode(message, read));
    const std::string_view pear = "pear";
    const std::string_view fig = "fig";
    const auto place = std::ranges::lower_bound(read.item, pear, std::ranges::less{}, &pair::first);
    REQUIRE(place != read.item.end());
    CHECK((*place).second == 5);
    CHECK(std::ranges::find(read.item, fig, &pair::first) == read.item.end());
}

// A view stands inside the elements of a view: an element is read with its own views.
TEST_CASE("a view of structs that hold views")
{
    const std::vector<route> routes{
        {"north", {{1, 2}, {3, 4}}, {"a", "bc"}}, {"empty", {}, {}}, {"south", {{5, 6}}, {"d"}}};
    const bytes message = schema_message(routes);
    struct_with<array_view<viewed_route>> read{};
    for (const bool is_checked : {true, false}) {
        const cbor::decode_result r =
            is_checked ? cbor::schema::decode(message, read) : cbor::schema::unverified_decode(message, read);
        REQUIRE(r);
        CHECK(std::ranges::equal(read.item, routes, [](const viewed_route &a, const route &b) {
            return a.name == b.name && std::ranges::equal(a.points, b.points) &&
                   std::ranges::equal(a.places, b.places);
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

// The unverified read trusts the peer. Whatever byte is wrong, it refuses the message, or an access throws,
// or the loop gives some elements; it never reads outside the message, which the sanitizers check, and the
// texts that a loop over all elements gives never have more bytes than the message.
TEST_CASE("a broken message never leads a view outside the message")
{
    const std::vector<route> routes{{"north", {{1, 2}}, {"a", "bc"}}, {"south", {{5, 6}}, {"d", "ef"}}};
    const bytes message = schema_message(routes);
    std::size_t count_of_the_throws = 0;
    for (std::size_t place = 0; place < message.size(); ++place) {
        for (const std::byte other : {std::byte{0x00}, std::byte{0x01}, std::byte{0x05}, std::byte{0x10},
                                      std::byte{0x7f}, std::byte{0xff}}) {
            const bytes wrong = ways::changed(message, place, bytes{other});
            struct_with<array_view<viewed_route>> read{};
            const cbor::decode_result r = cbor::schema::unverified_decode(wrong, read);
            if (!r)
                continue;
            std::size_t bytes_of_the_texts = 0;
            try {
                for (const viewed_route &one : read.item) {
                    bytes_of_the_texts += one.name.size();
                    for (const std::string_view text : one.places)
                        bytes_of_the_texts += text.size();
                }
            } catch (const std::invalid_argument &) {
                ++count_of_the_throws;
            }
            CHECK(bytes_of_the_texts <= message.size());
        }
    }
    CHECK(count_of_the_throws > 0);
}
