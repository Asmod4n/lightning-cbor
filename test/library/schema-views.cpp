// cbor::schema::view reads each member where it lies in the message. The struct of the standard library types
// writes the message, and the view must give what that struct holds. A message that lies about a length ends
// a loop, gives the first error as a value, and makes no read outside, which the sanitizers check.
#include "ways.hpp"

#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace
{

using cbor::errc;
using cbor::schema::view;
using ways::bytes;

struct point {
    std::int32_t x = 0;
    float y = 0;
    bool operator==(const point &) const = default;
};
struct place {
    std::string name;
    std::uint32_t height = 0;
};
struct route {
    std::string name;
    point start;
    std::vector<place> places;
    std::uint16_t number = 0;
};
struct atlas {
    std::uint8_t edition = 0;
    std::vector<route> routes;
    place capital;
};
// One member of each kind that is no container.
struct mixed {
    std::vector<std::byte> raw;
    std::optional<std::string> with_a_text;
    std::optional<std::string> with_nothing;
    std::optional<std::uint32_t> with_a_number;
    std::variant<std::uint32_t, std::string> choice;
    std::variant<place, route> choice_by_tag;
    std::tuple<std::uint8_t, std::string, std::vector<std::uint16_t>> in_order;
    std::array<std::string, 2> two;
    cbor::tagged_item<std::string, 32> address;
    std::u8string letters;
};
// The library finds no member of this class alone, so the description lists them, in another order.
class described
{
  public:
    std::uint32_t first = 0;
    std::string second;
    std::uint32_t third = 0;
    explicit described(std::uint32_t number = 0) : first{number} {}
};

template <class Container> struct holds {
    std::uint8_t before = 0;
    Container item;
    std::string after;
};

} // namespace

CBOR_DEFINE_TYPE(point, 2101);
CBOR_DEFINE_TYPE(place, 2102);
CBOR_DEFINE_TYPE(route, 2103);
CBOR_DEFINE_TYPE(atlas, 2104);
CBOR_DEFINE_TYPE(mixed, 2105);
CBOR_DEFINE_TYPE_MEMBERS(described, 2106, third, second, first);
template <class Container> struct cbor::describe_members<holds<Container>> {
    static constexpr std::uint64_t tag{2107};
};

namespace
{

template <class T>
cbor::decode_result bind_the_view(bytes message, cbor::owning<view<T>> &value, bool is_checked)
{
    return is_checked ? cbor::schema::decode(std::move(message), value)
                      : cbor::schema::unverified_decode(std::move(message), value);
}

template <class InPlace, class T> bool is_the_same(const InPlace &in_place, const T &value)
{
    if constexpr (requires { value.first; }) {
        return is_the_same(in_place.first, value.first) && is_the_same(in_place.second, value.second);
    } else if constexpr (requires { value.has_value(); }) {
        return in_place.has_value() == value.has_value() &&
               (!value.has_value() || is_the_same(*in_place, *value));
    } else if constexpr (std::equality_comparable_with<InPlace, T>) {
        return in_place == value;
    } else {
        std::size_t count = 0;
        auto expected = value.begin();
        for (const auto &element : in_place) {
            if (expected == value.end() || !is_the_same(element, *expected))
                return false;
            std::ranges::advance(expected, 1);
            ++count;
        }
        return count == value.size();
    }
}

template <class Container> void the_view_gives_the_elements(const Container &container)
{
    using root = holds<Container>;
    const bytes message = ways::encoded_by_schema(root{7, container, "after"});
    for (const bool is_checked : {true, false}) {
        CAPTURE(is_checked);
        cbor::owning<view<root>> bound;
        const cbor::decode_result r = bind_the_view(message, bound, is_checked);
        view<root> &read = *bound;
        REQUIRE(r);
        CHECK(r.offset == message.size());
        const auto item = read.template get<&root::item>();
        CHECK(is_the_same(item, container));
        CHECK(item.size() == container.size());
        CHECK(item.empty() == container.empty());
        std::size_t index = 0;
        for (const auto &expected : container)
            CHECK(is_the_same(item[index++], expected));
        CHECK_THROWS_AS(std::ignore = item[container.size()], std::invalid_argument);
        CHECK_THROWS_AS(std::ignore = item[std::numeric_limits<std::size_t>::max()], std::invalid_argument);
        CHECK(read.template get<&root::before>() == 7);
        CHECK(read.template get<&root::after>() == "after");
        CHECK(read);
        for (std::size_t count = 0; count < message.size(); ++count) {
            CAPTURE(count);
            const bytes cut = ways::the_first(count, message);
            const cbor::decode_result of_the_cut = bind_the_view(cut, bound, is_checked);
            CHECK(of_the_cut.ec == errc::unexpected_end);
            CHECK(!read);
            CHECK(read.template get<&root::item>().empty());
        }
    }
}

atlas an_atlas()
{
    return {3,
            {{"north", {1, 0.5F}, {{"a", 10}, {"bc", 20}}, 1},
             {"empty", {}, {}, 2},
             {"south", {}, {{"d", 30}}, 3}},
            {"middle", 40}};
}

// Adds up everything that the view of an atlas gives. A read of a message that lies must end too.
std::uint64_t sum_of_the_atlas(view<atlas> &read)
{
    std::uint64_t sum = read.get<&atlas::edition>();
    for (const auto of_the_route : read.get<&atlas::routes>()) {
        sum += of_the_route.get<&route::name>().size() + of_the_route.get<&route::number>();
        for (const auto of_the_place : of_the_route.get<&route::places>())
            sum += of_the_place.get<&place::name>().size() + of_the_place.get<&place::height>();
    }
    const auto capital = read.get<&atlas::capital>();
    return sum + capital.get<&place::name>().size() + capital.get<&place::height>();
}

} // namespace

TEST_CASE("a view gives the elements of the container that wrote the message")
{
    the_view_gives_the_elements(std::vector<point>{{1, 0.5F}, {-2, 1.5F}});
    the_view_gives_the_elements(std::vector<point>{});
    the_view_gives_the_elements(std::deque<point>{{1, 0.5F}});
    the_view_gives_the_elements(std::vector<std::uint16_t>{1, 258, 65535});
    the_view_gives_the_elements(std::vector<double>{0.1, -2.5});
    the_view_gives_the_elements(std::list<std::string>{"a", "", "a longer text"});
    the_view_gives_the_elements(std::vector<std::string>{});
    the_view_gives_the_elements(std::vector<std::vector<std::string>>{{"a", "b"}, {}, {"c"}});
    the_view_gives_the_elements(std::vector<std::optional<std::string>>{"a", std::nullopt});
    the_view_gives_the_elements(std::set<std::uint32_t>{3, 1, 2});
    the_view_gives_the_elements(std::set<std::string>{"b", "aa"});
    the_view_gives_the_elements(std::unordered_set<std::uint32_t>{3, 1, 2});
    the_view_gives_the_elements(std::map<std::uint8_t, point>{{1, {2, 3}}, {4, {}}});
    the_view_gives_the_elements(std::map<std::string, std::uint32_t>{{"b", 1}, {"aa", 2}});
    the_view_gives_the_elements(std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {1, "one"}});
    the_view_gives_the_elements(
        std::map<std::string, std::vector<std::string>>{{"b", {"x", "y"}}, {"a", {}}});
}

TEST_CASE("a view gives each kind of member")
{
    const mixed value{
        {std::byte{1}, std::byte{2}}, "text",         std::nullopt, 9,         "chosen", place{"top", 5},
        {4, "in order", {6, 7}},      {"one", "two"}, {"http://a"}, u8"\u00e4"};
    const bytes message = ways::encoded_by_schema(value);
    for (const bool is_checked : {true, false}) {
        cbor::owning<view<mixed>> bound;
        const cbor::decode_result r = bind_the_view(message, bound, is_checked);
        REQUIRE(r);
        view<mixed> &read = *bound;
        CHECK(std::ranges::equal(read.get<&mixed::raw>(), value.raw));
        CHECK(read.get<&mixed::with_a_text>() == "text");
        CHECK(!read.get<&mixed::with_nothing>().has_value());
        CHECK(read.get<&mixed::with_a_number>() == 9U);
        CHECK(std::get<1>(read.get<&mixed::choice>()) == "chosen");
        CHECK(std::get<0>(read.get<&mixed::choice_by_tag>()).get<&place::name>() == "top");
        const auto [number, text, numbers] = read.get<&mixed::in_order>();
        CHECK(number == 4);
        CHECK(text == "in order");
        CHECK(is_the_same(numbers, std::vector<std::uint16_t>{6, 7}));
        CHECK(is_the_same(read.get<&mixed::two>(), value.two));
        CHECK(read.get<&mixed::address>() == "http://a");
        CHECK(read.get<&mixed::letters>() == "\xc3\xa4");
        CHECK(read);
    }
}

// The members of one type differ only by their place, so the pointer must find the right one.
TEST_CASE("a pointer to a member finds the member of a described class")
{
    described value{1};
    value.second = "two";
    value.third = 3;
    cbor::owning<view<described>> read;
    REQUIRE(ways::is_a_success(cbor::schema::decode(ways::encoded_by_schema(value), read)));
    CHECK(read->get<&described::first>() == 1);
    CHECK(read->get<&described::second>() == "two");
    CHECK(read->get<&described::third>() == 3);
}

TEST_CASE("a view goes through structs that hold structs, and binds to one message after another")
{
    bytes messages = ways::encoded_by_schema(an_atlas());
    const std::size_t size_of_one = messages.size();
    cbor::schema::encode(messages, atlas{9, {}, {"x", 1}});
    for (const bool is_checked : {true, false}) {
        cbor::owning<view<atlas>> read;
        REQUIRE(ways::is_a_success(bind_the_view(messages, read, is_checked)));
        CHECK(read->result().offset == size_of_one);
        CHECK(sum_of_the_atlas(*read) == 3 + (5 + 1 + 1 + 10 + 2 + 20) + (5 + 2) + (5 + 3 + 1 + 30) + 6 + 40);
        CHECK(*read);
        // The message comes back, and the view that no message is bound to gives nothing.
        bytes second = std::move(read).base();
        CHECK(second == messages);
        CHECK(!*read);
        CHECK(sum_of_the_atlas(*read) == 0);
        second.erase(second.begin(), second.begin() + static_cast<std::ptrdiff_t>(size_of_one));
        REQUIRE(ways::is_a_success(bind_the_view(second, read, is_checked)));
        CHECK(sum_of_the_atlas(*read) == 9 + 1 + 1);
    }
}

// The keys of a std::map are sorted, so the index finds one key with no look at the others.
TEST_CASE("a key is found by its index in a view of a map")
{
    using root = holds<std::map<std::string, std::uint32_t>>;
    bytes message = ways::encoded_by_schema(root{0, {{"apple", 3}, {"pear", 5}, {"plum", 2}}, ""});
    cbor::owning<view<root>> read;
    REQUIRE(ways::is_a_success(cbor::schema::unverified_decode(std::move(message), read)));
    const auto prices = read->get<&root::item>();
    const auto found =
        std::ranges::lower_bound(std::views::iota(std::size_t{0}, prices.size()), std::string_view{"pear"},
                                 std::ranges::less{}, [&](std::size_t index) { return prices[index].first; });
    CHECK(prices[*found] == std::pair{std::string_view{"pear"}, std::uint32_t{5}});
}

// A loop that ends early gives fewer elements than size() says. An algorithm that takes the size first would
// leave elements with no value, so the range has no size for the algorithms.
TEST_CASE("the elements in place are an input range with no size")
{
    using elements = decltype(std::declval<view<atlas> &>().get<&atlas::routes>());
    static_assert(std::ranges::input_range<elements> && std::ranges::view<elements>);
    static_assert(!std::ranges::forward_range<elements> && !std::ranges::sized_range<elements>);
    using numbers =
        decltype(std::declval<view<holds<std::vector<int>>> &>().get<&holds<std::vector<int>>::item>());
    static_assert(std::ranges::input_range<numbers> && !std::ranges::sized_range<numbers>);
    CHECK(true);
}

TEST_CASE("a view that no message is bound to holds an error and gives nothing")
{
    view<atlas> read;
    CHECK(!read);
    CHECK(sum_of_the_atlas(read) == 0);
    CHECK(!read);
}

// The checked decode of a view builds no object, so it has a walk of its own. It must find each fault at the
// place where the decode into the struct finds it.
TEST_CASE("decode of a view refuses the messages that decode of the struct refuses")
{
    const auto gives_the_same = []<class T>(const T &value) {
        const bytes message = ways::encoded_by_schema(value);
        for (std::size_t at = 0; at < message.size(); ++at) {
            for (const std::byte other :
                 {std::byte{0x00}, std::byte{0x05}, std::byte{0xf5}, std::byte{0xff}}) {
                CAPTURE(at);
                bytes wrong = ways::changed(message, at, bytes{other});
                T copied{};
                cbor::owning<view<T>> viewed;
                const cbor::decode_result expected = cbor::schema::decode(wrong, copied);
                const cbor::decode_result found = cbor::schema::decode(std::move(wrong), viewed);
                CHECK(found.ec == expected.ec);
                CHECK(found.offset == expected.offset);
                CHECK(viewed->result().ec == expected.ec);
            }
        }
    };
    gives_the_same(an_atlas());
    gives_the_same(
        mixed{{std::byte{1}}, "a", {}, 9, "b", place{"c", 5}, {4, "d", {6}}, {"e", "f"}, {"g"}, u8"h"});
    gives_the_same(holds<std::vector<point>>{1, {{1, 2}, {3, 4}}, "a"});
    gives_the_same(holds<std::map<std::uint32_t, std::string>>{1, {{1, "b"}, {2, "c"}}, "a"});
    gives_the_same(holds<std::set<std::uint32_t>>{1, {1, 2}, "a"});
}

// Each byte of the message lies once. The loops must end, and an error must have a place in the message.
TEST_CASE("the unverified read of a message that lies ends and stays inside the message")
{
    const bytes message = ways::encoded_by_schema(an_atlas());
    std::size_t count_of_the_refused = 0;
    for (std::size_t at = 0; at < message.size(); ++at) {
        for (const std::byte other :
             {std::byte{0x00}, std::byte{0x01}, std::byte{0x10}, std::byte{0x7f}, std::byte{0xff}}) {
            CAPTURE(at);
            cbor::owning<view<atlas>> read;
            const cbor::decode_result r =
                cbor::schema::unverified_decode(ways::changed(message, at, bytes{other}), read);
            std::ignore = sum_of_the_atlas(*read);
            CHECK((r || !*read));
            CHECK(read->result().offset <= message.size());
            count_of_the_refused += *read ? 0U : 1U;
        }
    }
    CHECK(count_of_the_refused > 0);
}

// The error names the entry of the jump table whose text does not lie inside the message, and the loop gives
// the elements before it.
TEST_CASE("a text that claims too many bytes ends the loop, and the view keeps the first error")
{
    using root = holds<std::vector<std::string>>;
    const std::vector<std::string> texts{"first", "second", "third"};
    const bytes message = ways::encoded_by_schema(root{1, texts, "after"});
    const auto text = std::ranges::search(message, std::string_view{"second"}, {},
                                          [](std::byte one) { return static_cast<char>(one); });
    REQUIRE(!text.empty());
    // The count of a text has four bytes. The first of them says 2 to the power of 24 bytes and more here.
    constexpr std::size_t size_of_a_count = 4;
    const auto place_of_the_count =
        static_cast<std::size_t>(text.begin() - message.begin()) - size_of_a_count;
    cbor::owning<view<root>> bound;
    REQUIRE(ways::is_a_success(cbor::schema::unverified_decode(
        ways::changed(message, place_of_the_count, bytes{std::byte{1}}), bound)));
    view<root> &read = *bound;
    std::vector<std::string_view> given;
    for (const std::string_view one : read.get<&root::item>())
        given.push_back(one);
    CHECK(given == std::vector<std::string_view>{"first", ""});
    CHECK(!read);
    CHECK(read.result().ec == errc::unexpected_end);
    CHECK(read.result().offset < place_of_the_count);
    const cbor::decode_result first_error = read.result();
    std::ignore = read.get<&root::item>()[1];
    CHECK(read.result().offset == first_error.offset);
    CHECK(read.get<&root::after>() == "after");
}
