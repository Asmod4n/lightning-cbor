// A std::variant in cbor::structs is the item of its alternative and nothing more. The read selects the
// alternative by the tag of the item, or by its head where the alternative has no tag. In cbor::schema a
// variant of tagged alternatives is that item too, and every other variant is an array of two: the index of
// the alternative and its item.
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <variant>

namespace
{

// The heads of the tags have one, three, five and nine bytes.
struct snail {
    std::int64_t speed = 0;
    bool operator==(const snail &) const = default;
};
struct dog {
    std::string name;
    std::int64_t legs = 0;
    bool operator==(const dog &) const = default;
};
struct cat {
    std::string name;
    bool sleeps = false;
    bool operator==(const cat &) const = default;
};
struct bird {
    std::string song;
    bool operator==(const bird &) const = default;
};
struct fish {
    std::uint8_t fins = 0;
    bool operator==(const fish &) const = default;
};
using code = cbor::tagged_item<std::string, 3103>;
using pet = std::variant<dog, cat, fish, bird, snail, code>;

struct owner {
    std::string name;
    pet first;
    std::vector<pet> others;
    std::map<std::uint8_t, pet> by_number;
    std::optional<pet> guest;
    bool operator==(const owner &) const = default;
};
struct size {
    std::int64_t width = 0;
    std::int64_t height = 0;
    bool operator==(const size &) const = default;
};
enum class colour : std::uint8_t { red = 1, blue = 200 };

// Alternatives that come with a tag or with none.
struct any_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const any_point &) const = default;
};
struct plain_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
};
struct array_of_two {
    std::uint8_t a = 0;
    std::uint8_t b = 0;
    bool operator==(const array_of_two &) const = default;
};
struct array_of_three {
    std::string a, b, c;
    bool operator==(const array_of_three &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(snail, 31);
CBOR_DEFINE_TYPE(dog, 3101);
CBOR_DEFINE_TYPE(cat, 3102);
CBOR_DEFINE_TYPE(bird, 70000);
CBOR_DEFINE_TYPE(fish, std::numeric_limits<std::uint64_t>::max() - 1);
CBOR_DEFINE_TYPE(owner, 3104);
CBOR_DEFINE_TYPE(colour, 3105);
CBOR_DEFINE_TYPE(any_point, cbor::optional_tag{3106});
CBOR_DEFINE_TYPE_ELEMENTS(array_of_two, cbor::untagged, a, b);
CBOR_DEFINE_TYPE_ELEMENTS(array_of_three, cbor::optional_tag{3107}, a, b, c);
namespace
{

using cbor::errc;
using cbor::tagged_item;
using ways::bytes;
using ways::encoded;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
constexpr std::size_t size_of_a_tag = 3;

static_assert(holds_at_compile_time(std::variant<snail, fish>{fish{7}}));
static_assert(holds_at_compile_time(std::variant<std::uint64_t, std::string>{std::string{"a"}}));

} // namespace

TEST_CASE("a tag selects the alternative, and the bytes are the bytes of the alternative alone")
{
    const pet before{cat{"before", true}};
    CHECK(every_way_but_replace(pet{dog{"rex", 4}}, before) == encoded(dog{"rex", 4}));
    CHECK(every_way_but_replace(pet{cat{"tom", true}}) == encoded(cat{"tom", true}));
    CHECK(every_way_but_replace(pet{fish{7}}, before) == encoded(fish{7}));
    CHECK(every_way_but_replace(pet{bird{"tweet"}}, before) == encoded(bird{"tweet"}));
    CHECK(every_way_but_replace(pet{snail{1}}, before) == encoded(snail{1}));
    CHECK(every_way_but_replace(pet{code{"abc"}}, before) == encoded(code{"abc"}));
    CHECK(ways::schema_item(pet{bird{"tweet"}}) == ways::schema_item(bird{"tweet"}));
    const owner value{"ann",
                      dog{"rex", 4},
                      {cat{"tom", false}, snail{2}, dog{"b", 3}},
                      {{1, fish{2}}, {2, code{"q"}}},
                      bird{"la"}};
    every_way_but_replace(value);
    every_way_but_replace(owner{"ann", snail{1}, {}, {}, std::nullopt}, value);

    using two = std::variant<dog, cat>;
    structs_refuse<two>(encoded(fish{3}), errc::incorrect_type, 0, cat{"before", true});
    structs_refuse<two>(encoded(std::map<std::string, std::string>{{"name", "x"}}), errc::incorrect_type, 0,
                        cat{"before", true});
    // The tag of a cat before a text: the error stands at the content.
    const bytes text_as_a_cat =
        joined(ways::the_first(size_of_a_tag, encoded(cat{})), encoded(std::string{"abc"}));
    structs_refuse<std::variant<dog, cat, code>>(text_as_a_cat, errc::incorrect_type, size_of_a_tag,
                                                 code{"before"});
    // In cbor::schema the tag selects the read that runs, so the unverified read refuses another tag too.
    schema_refuses<two>(schema_message(pet{code{"abc"}}), errc::incorrect_type,
                        ways::place_in_the_struct<two>, errc::incorrect_type);
}

// The major types stand in RFC 8949, section 3.1, and the simple values and floats of major type 7 in
// section 3.3.
TEST_CASE("the head of an item selects an alternative with no tag")
{
    using any_item = std::variant<std::uint64_t, std::int64_t, bytes, std::string, std::vector<std::string>,
                                  size, snail, bool, std::nullptr_t, double, cbor::simple_value>;
    const any_item before{std::string{"before"}};
    CHECK(every_way_of_structs(any_item{std::uint64_t{24}}, before) == encoded(24));
    CHECK(every_way_of_structs(any_item{std::int64_t{-500}}, before) == encoded(-500));
    CHECK(every_way_of_structs(any_item{bytes(2)}, before) == encoded(bytes(2)));
    CHECK(every_way_of_structs(any_item{std::string{"text"}}) == encoded(std::string{"text"}));
    CHECK(every_way_of_structs(any_item{std::vector<std::string>{"a"}}, before) ==
          encoded(std::vector<std::string>{"a"}));
    CHECK(every_way_of_structs(any_item{size{2, -1}}, before) == encoded(size{2, -1}));
    CHECK(every_way_of_structs(any_item{snail{3}}, before) == encoded(snail{3}));
    CHECK(every_way_of_structs(any_item{true}, before) == encoded(true));
    CHECK(every_way_of_structs(any_item{nullptr}, before) == encoded(nullptr));
    CHECK(every_way_of_structs(any_item{1.5}, before) == encoded(1.5));
    CHECK(every_way_of_structs(any_item{cbor::simple_value{std::uint8_t{255}}}, before) ==
          encoded(cbor::simple_value{std::uint8_t{255}}));

    using number_or_text = std::variant<std::uint64_t, std::string>;
    using number_or_list = std::variant<std::uint64_t, std::vector<std::uint64_t>>;
    structs_refuse<number_or_text>(encoded(1.5), errc::incorrect_type, 0, "before");
    structs_refuse<number_or_text>(ways::the_first(2, encoded(70000)), errc::unexpected_end, 2, "before");
    structs_refuse<std::vector<number_or_text>>(encoded(std::tuple<int, double>{1, 2.5}),
                                                errc::incorrect_type, 2, {"before"});
    structs_refuse<number_or_list>(encoded(std::tuple<int, std::string>{1, "x"}), errc::incorrect_type, 2,
                                   7U);
}

// CBOR writes a signed value of 0 or more with major type 0, so that one reads back as the unsigned
// alternative.
TEST_CASE("an integer selects the unsigned alternative, or the signed one where only that one holds it")
{
    using number = std::variant<std::int64_t, std::uint64_t>;
    using limits = std::numeric_limits<std::int64_t>;
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    structs_read(encoded(number{std::int64_t{5}}), number{std::uint64_t{5}});
    structs_read(encoded(-1), number{std::int64_t{-1}});
    structs_read(encoded(limits::min()), number{limits::min()});
    structs_read(encoded(greatest), number{greatest});
    using only_signed = std::variant<std::int64_t, std::string>;
    structs_read(encoded(7U), only_signed{std::int64_t{7}});
    structs_refuse<only_signed>(encoded(greatest), errc::result_out_of_range, 0, "before");
    using small = std::variant<std::uint8_t, std::int16_t>;
    structs_read(encoded(255), small{std::uint8_t{255}});
    structs_read(encoded(256), small{std::int16_t{256}});
    structs_read(encoded(-128), small{std::int16_t{-128}});
    structs_refuse<small>(encoded(40000), errc::result_out_of_range, 0, std::uint8_t{7});
    structs_refuse<small>(encoded(-40000), errc::result_out_of_range, 0, std::uint8_t{7});
}

TEST_CASE("each kind of type is an alternative beside others")
{
    using seconds = std::chrono::sys_seconds;
    using set = std::set<std::string>;
    using time_or_set = std::variant<seconds, set>;
    every_way_but_replace(time_or_set{seconds{std::chrono::seconds{1}}}, set{"before"});
    every_way_but_replace(time_or_set{set{"a", "b"}});
    using fine = std::chrono::sys_time<std::chrono::milliseconds>;
    using time_or_text = std::variant<std::string, fine, std::chrono::year_month_day>;
    every_way_but_replace(time_or_text{fine{std::chrono::milliseconds{-1500}}}, "before");
    every_way_but_replace(time_or_text{std::chrono::year{1980} / 12 / 8}, "before");
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 wide;
    using time_or_integer = std::variant<seconds, wide>;
    every_way_of_structs(time_or_integer{seconds{std::chrono::seconds{1}}}, wide{1});
    every_way_of_structs(time_or_integer{wide{5}});
    every_way_of_structs(time_or_integer{wide{std::numeric_limits<std::uint64_t>::max()} + 1});
#endif
    using colour_or_number = std::variant<std::uint8_t, colour>;
    every_way_of_structs(colour_or_number{colour::blue});
    every_way_of_structs(colour_or_number{std::uint8_t{200}}, colour::red);
    structs_refuse<colour_or_number>(encoded(tagged_item<std::string, 3105>{"red"}), errc::incorrect_type,
                                     size_of_a_tag, colour::red);
    using maybe_text = std::variant<std::optional<std::string>, std::uint8_t>;
    every_way_but_replace(maybe_text{std::optional<std::string>{}}, std::uint8_t{1});
    every_way_but_replace(maybe_text{std::optional<std::string>{"a"}}, std::uint8_t{1});
    every_way_but_replace(maybe_text{std::uint8_t{7}});
    using nested = std::variant<std::variant<std::string, bool>, std::uint8_t>;
    every_way_but_replace(nested{std::variant<std::string, bool>{true}}, std::uint8_t{1});
    every_way_but_replace(nested{std::variant<std::string, bool>{"b"}}, std::uint8_t{1});
    using key = std::variant<std::uint64_t, std::string>;
    every_way_but_replace(std::map<key, std::int64_t>{{key{std::uint64_t{1}}, 10}, {key{"a"}, 20}});
    using mixed = std::variant<snail, std::int64_t, std::string>;
    every_way_but_replace(std::vector<mixed>{snail{1}, std::int64_t{-3}, "s"});
    using empty_or = std::variant<std::monostate, std::uint16_t>;
    CHECK(ways::fault_of_schema(std::vector<empty_or>{std::monostate{}, std::uint16_t{515}}, {}).way ==
          nullptr);

    using text_or_point = std::variant<std::string, any_point>;
    every_way_but_replace(text_or_point{any_point{3, 4}}, "before");
    structs_read(encoded(plain_point{1, 2}), text_or_point{any_point{1, 2}});
    using number_or_code = std::variant<std::uint8_t, tagged_item<std::string, cbor::optional_tag{3700}>>;
    every_way_but_replace(number_or_code{tagged_item<std::string, cbor::optional_tag{3700}>{"tagged"}});
    structs_read(encoded(std::string{"plain"}),
                 number_or_code{tagged_item<std::string, cbor::optional_tag{3700}>{"plain"}});
    structs_refuse<number_or_code>(encoded(tagged_item<int, 3700>{5}), errc::incorrect_type, size_of_a_tag,
                                   std::uint8_t{1});
    // The count of the array selects one of two structs with elements.
    using either = std::variant<array_of_three, array_of_two>;
    every_way_of_structs(either{array_of_two{3, 4}});
    every_way_of_structs(either{array_of_three{"a", "b", "c"}}, array_of_two{});
    structs_read(encoded(std::vector<std::string>{"a", "b", "c"}), either{array_of_three{"a", "b", "c"}});
    structs_refuse<either>(encoded(std::vector<std::string>{"a"}), errc::incorrect_type, 0,
                           array_of_two{1, 2});
}

TEST_CASE("cbor::schema refuses an index that the variant does not have, and another head")
{
    using three = std::variant<std::string, std::uint32_t, std::uint16_t>;
    using two = std::variant<std::string, std::uint32_t>;
    const std::size_t place = ways::place_in_the_struct<two>;
    const std::size_t place_of_the_index = place + 1;
    every_way_but_replace(two{std::uint32_t{70000}}, "before");
    every_way_but_replace(two{"a text"}, std::uint32_t{1});
    schema_refuses<two>(schema_message(three{std::uint16_t{5}}), errc::result_out_of_range,
                        place_of_the_index, errc::result_out_of_range);
    const bytes message = schema_message(two{std::uint32_t{5}});
    schema_refuses<two>(ways::changed(message, place, encoded(true)), errc::incorrect_type, place);
    schema_refuses<two>(ways::changed(message, place_of_the_index, encoded(true)), errc::incorrect_type,
                        place);
}

// A variant holds no value after an exception in emplace: here a std::deque longer than its max_size throws.
// libstdc++ keeps the old value where the new alternative is a std::string or a std::vector, so the
// alternative is a std::deque.
TEST_CASE("encode throws for a variant that holds no value and leaves the destination as it was")
{
    using texts = std::deque<std::string>;
    using either = std::variant<std::uint8_t, texts>;
    ways::holds_before_a_text<either> holder{1, std::uint8_t{1}, "text", 3};
    CHECK_THROWS_AS(holder.item.emplace<1>(texts{}.max_size() + 1), std::length_error);
    REQUIRE(holder.item.valueless_by_exception());
    const bytes before = encoded(std::string{"before"});
    bytes grown = before;
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, holder.item), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, holder), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(grown, holder), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(fixed, holder.item), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, holder), std::invalid_argument);
    CHECK(grown == before);
}
