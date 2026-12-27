// A path of cbor::schema goes to its member by the places in the message: at_path reads it, a wildcard and a
// slice walk over the elements, and replace_at_path writes a member of a fixed size.
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace
{

struct engine {
    std::uint32_t cc;
    bool turbo;
    bool operator==(const engine &) const = default;
};
struct car {
    std::string make;
    std::vector<engine> engines;
    std::vector<std::uint16_t> sizes;
    std::optional<std::uint8_t> seats;
    std::uint32_t weight;
    bool operator==(const car &) const = default;
};
struct lot {
    std::uint16_t id;
    std::vector<car> cars;
    std::array<std::uint8_t, 3> ids;
    std::array<engine, 2> spare;
    std::optional<std::array<std::uint32_t, 3>> numbers;
    std::optional<std::array<engine, 2>> two;
    std::deque<std::string> names;
    std::list<std::int16_t> list;
    bool operator==(const lot &) const = default;
};
// A struct of a fixed size with each kind of member that replace_at_path writes.
struct fixed_car {
    std::uint16_t id;
    std::int64_t stamp;
    engine motor;
    std::array<engine, 2> spare;
    std::chrono::year_month_day sold;
    bool operator==(const fixed_car &) const = default;
};
struct other_engine {
    float cc;
    bool turbo;
};

// A walk fills this struct in one piece where the compiler has reflection and the function takes it as a
// value.
enum class kind : std::uint16_t { plain = 1, other = 65535 };
struct reading {
    std::uint8_t a;
    std::int8_t b;
    std::uint16_t c;
    std::int16_t d;
    std::uint32_t e;
    std::int32_t f;
    std::uint64_t g;
    std::int64_t h;
    float i;
    double j;
    bool k;
    kind l;
    bool m;
    bool operator==(const reading &) const = default;
};
// Three structs beside that case: a small one, one with a text, and one of exactly 64 bytes.
struct small {
    std::uint64_t a;
    std::int32_t b;
    double c;
    bool operator==(const small &) const = default;
};
struct named {
    std::string name;
    std::uint64_t a, b, c, d;
    bool operator==(const named &) const = default;
};
struct of_eight_words {
    std::uint64_t a;
    std::int64_t b;
    double c;
    std::uint32_t d;
    std::int16_t e;
    bool f;
    std::uint64_t g, h, i, j;
    bool operator==(const of_eight_words &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(engine, 2301);
CBOR_DEFINE_TYPE(car, 2302);
CBOR_DEFINE_TYPE(lot, 2303);
CBOR_DEFINE_TYPE(fixed_car, 2304);
CBOR_DEFINE_TYPE(other_engine, 2301);
CBOR_DEFINE_TYPE(reading, 2305);
CBOR_DEFINE_TYPE(small, 2306);
CBOR_DEFINE_TYPE(named, 2307);
CBOR_DEFINE_TYPE(of_eight_words, 2308);
namespace
{

using cbor::errc;
using cbor::schema::at_path;
using cbor::schema::replace_at_path;
using cbor::schema::unverified_at_path;
using ways::bytes;
using ways::changed;
using ways::encoded_by_schema;
using ways::schema_item;
using ways::the_first;
constexpr std::size_t size_of_a_tag = 3;
constexpr std::size_t size_of_an_entry = 5;

lot a_lot()
{
    return {515,
            {{"alpha", {{16, false}, {17, true}}, {1, 2, 3}, 4, 1100},
             {"be", {}, {}, std::nullopt, 2200},
             {"gamma, the long one", {{18, false}}, {9}, 5, 3300},
             {"d", {{19, true}, {20, true}, {21, false}}, {7, 8}, std::nullopt, 4400}},
            {7, 8, 9},
            {{{14, true}, {15, false}}},
            {{7, 8, 9}},
            {{{{1, true}, {2, false}}}},
            {"first name", "", "third"},
            {-1, 2, 300}};
}

// The path reads the value in both modes, and the bytes of the value stand at the place of the result. A cut
// gives the whole value, or it is the end of the bytes and the value is empty.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives(const bytes &message, const T &value, const bytes &item, Index... index)
{
    T read{}, trusted{};
    const auto r = at_path<path, Root>(message, read, index...);
    const auto u = unverified_at_path<path, Root>(message, trusted, index...);
    if (!r || !u || read != value || trusted != value || r.offset != u.offset ||
        !std::ranges::equal(std::span{message}.subspan(r.offset, item.size()), item))
        return false;
    for (std::size_t count = 0; count < message.size(); ++count) {
        const bytes cut = the_first(count, message);
        read = trusted = value;
        const auto of_the_cut = at_path<path, Root>(cut, read, index...);
        const auto without_a_check = unverified_at_path<path, Root>(cut, trusted, index...);
        if (of_the_cut.ec != without_a_check.ec || read != trusted)
            return false;
        if (of_the_cut ? count < r.offset + item.size() || read != value
                       : of_the_cut.ec != errc::unexpected_end || read != T{})
            return false;
    }
    return true;
}
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives_the_member(const bytes &message, const T &value, Index... index)
{
    return gives<path, Root>(message, value, schema_item(value), index...);
}
// An element of a typed array has no head.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool gives_the_element(const bytes &message, const T &value, Index... index)
{
    const auto little_endian = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
    return gives<path, Root>(message, value, bytes(little_endian.begin(), little_endian.end()), index...);
}

// The place and the code of the checked read. The unverified read gives `of_unverified`, and errc{} says that
// it reads.
template <cbor::path_expression path, class Root, class T, class... Index>
bool fails(const bytes &message, const T &before, errc code, std::size_t place, errc of_unverified,
           Index... index)
{
    T read = before, trusted = before;
    const auto r = at_path<path, Root>(message, read, index...);
    const auto u = unverified_at_path<path, Root>(message, trusted, index...);
    return r.ec == code && r.offset == place && read == T{} && u.ec == of_unverified && (u || trusted == T{});
}
template <cbor::path_expression path, class Root, class T, class... Index>
bool finds_nothing(const bytes &message, const T &before, Index... index)
{
    T read = before, trusted = before;
    return at_path<path, Root>(message, read, index...).ec == errc::path_not_found && read == T{} &&
           unverified_at_path<path, Root>(message, trusted, index...).ec == errc::path_not_found &&
           trusted == T{};
}
template <cbor::path_expression path, class Root, class T> std::size_t place_of(const bytes &message)
{
    T read{};
    const auto r = at_path<path, Root>(message, read);
    REQUIRE(r);
    return r.offset;
}

static_assert(gives_the_member<"$.turbo", engine>(encoded_by_schema(engine{1600, true}), true));

} // namespace

TEST_CASE("a path of cbor::schema reads a member of each kind and an element of each container")
{
    const lot value = a_lot();
    const bytes message = encoded_by_schema(value);
    CHECK(gives_the_member<"$.id", lot>(message, value.id));
    CHECK(gives_the_member<"$.cars[2]", lot>(message, value.cars[2]));
    CHECK(gives_the_member<"$.cars[-1].weight", lot>(message, value.cars[3].weight));
    CHECK(gives_the_member<"$.cars[0].engines[1].cc", lot>(message, std::uint32_t{17}));
    CHECK(gives_the_member<"$.cars[{}].engines[{}]", lot>(message, engine{21, false}, -1, 2U));
    CHECK(gives_the_member<"$.cars[0].make", lot>(message, std::string{"alpha"}));
    CHECK(gives_the_member<"$.cars[0].seats", lot>(message, std::uint8_t{4}));
    CHECK(gives_the_element<"$.cars[3].sizes[1]", lot>(message, std::uint16_t{8}));
    CHECK(gives_the_element<"$.ids[2]", lot>(message, std::uint8_t{9}));
    CHECK(gives_the_member<"$.spare[{}]", lot>(message, value.spare[1], 1));
    CHECK(gives_the_element<"$.numbers[1]", lot>(message, std::uint32_t{8}));
    CHECK(gives_the_element<"$.numbers[{}]", lot>(message, std::uint32_t{7}, -3));
    CHECK(gives_the_member<"$.two[1].cc", lot>(message, std::uint32_t{2}));
    CHECK(gives_the_member<"$.names[2]", lot>(message, std::string{"third"}));
    CHECK(gives_the_element<"$.list[{}]", lot>(message, std::int16_t{300}, -1));

    const auto is_outside_of_each_container = [&](auto outside) {
        CAPTURE(outside);
        CHECK(finds_nothing<"$.cars[{}].weight", lot>(message, std::uint32_t{7}, outside));
        CHECK(finds_nothing<"$.names[{}]", lot>(message, std::string{"before"}, outside));
        CHECK(finds_nothing<"$.list[{}]", lot>(message, std::int16_t{7}, outside));
        CHECK(finds_nothing<"$.numbers[{}]", lot>(message, std::uint32_t{7}, outside));
        CHECK(finds_nothing<"$.spare[{}].cc", lot>(message, std::uint32_t{7}, outside));
    };
    for (const std::int64_t outside :
         {std::int64_t{4}, std::int64_t{-5}, std::numeric_limits<std::int64_t>::max(),
          std::numeric_limits<std::int64_t>::min()})
        is_outside_of_each_container(outside);
    for (const std::uint64_t outside : {std::uint64_t{4}, std::numeric_limits<std::uint64_t>::max()})
        is_outside_of_each_container(outside);
    CHECK(finds_nothing<"$.cars[1].sizes[0]", lot>(message, std::uint16_t{7}));
    CHECK(finds_nothing<"$.cars[1].seats", lot>(message, std::uint8_t{7}));
    CHECK(finds_nothing<"$.cars[{}].weight", lot>(encoded_by_schema(lot{}), std::uint32_t{7}, -1));
}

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

TEST_CASE("a path refuses a wrong head on its way at the place of the head")
{
    const bytes message = encoded_by_schema(a_lot());
    const bytes of_true = ways::encoded(true);
    const std::size_t numbers = place_of<"$.numbers", lot, decltype(lot::numbers)>(message);
    const std::size_t two = place_of<"$.two", lot, decltype(lot::two)>(message);
    const std::size_t list = place_of<"$.list", lot, decltype(lot::list)>(message);
    const std::size_t names = place_of<"$.names", lot, decltype(lot::names)>(message);
    const std::size_t third_car = place_of<"$.cars[2]", lot, car>(message);
    const std::size_t place_of_the_second_name = names + 1 + 5 + size_of_an_entry;
    CHECK(fails<"$.numbers[1]", lot>(changed(message, numbers, of_true), std::uint32_t{7},
                                     errc::incorrect_type, numbers, errc{}));
    CHECK(fails<"$.two[1].cc", lot>(changed(message, two, of_true), std::uint32_t{7}, errc::incorrect_type,
                                    two, errc{}));
    CHECK(fails<"$.list[1]", lot>(changed(message, list, of_true), std::int16_t{7}, errc::incorrect_type,
                                  list, errc{}));
    CHECK(fails<"$.cars[2].weight", lot>(changed(message, third_car, of_true), std::uint32_t{7},
                                         errc::incorrect_type, third_car, errc{}));
    CHECK(fails<"$.names[1]", lot>(changed(message, place_of_the_second_name, of_true), std::string{"before"},
                                   errc::incorrect_type, place_of_the_second_name, errc{}));
    CHECK(
        fails<"$.id", lot>(changed(message, 0, of_true), std::uint16_t{7}, errc::incorrect_type, 0, errc{}));
}

namespace
{

// What a walk gave: the error, its place and the bytes of each item, so that a NaN is equal to itself.
struct calls_of_a_walk {
    errc ec{};
    std::size_t place = 0;
    std::vector<bytes> items;
    bool operator==(const calls_of_a_walk &) const = default;
};
template <cbor::path_expression path, class Root, class Parameter, class... Index>
constexpr calls_of_a_walk walk(bool is_checked, const bytes &message, Index... index)
{
    calls_of_a_walk calls;
    const auto each = [&](Parameter item) { calls.items.push_back(ways::encoded(item)); };
    const auto r = is_checked ? at_path<path, Root>(message, each, index...)
                              : unverified_at_path<path, Root>(message, each, index...);
    calls.ec = r.ec;
    calls.place = r.offset;
    return calls;
}
// Both modes give each value in the order of the message, to a function that takes a value and to one that
// takes a reference. A cut gives the first of the values and the end of the bytes.
template <cbor::path_expression path, class Root, class T, class... Index>
constexpr bool walks(const bytes &message, std::size_t place, const std::vector<T> &values, Index... index)
{
    calls_of_a_walk expected{errc{}, place, {}};
    for (const T &value : values)
        expected.items.push_back(ways::encoded(value));
    for (const bool is_checked : {true, false}) {
        if (walk<path, Root, T>(is_checked, message, index...) != expected ||
            walk<path, Root, const T &>(is_checked, message, index...) != expected)
            return false;
        for (std::size_t count = 1; count < message.size(); ++count) {
            const calls_of_a_walk of_the_cut =
                walk<path, Root, T>(is_checked, the_first(count, message), index...);
            if (of_the_cut.ec == errc{} ? of_the_cut != expected
                                        : of_the_cut.ec != errc::unexpected_end ||
                                              std::ranges::mismatch(expected.items, of_the_cut.items).in2 !=
                                                  of_the_cut.items.end())
                return false;
        }
    }
    return true;
}
template <class T> using holder = ways::holds_before_a_text<std::vector<T>>;
static_assert(walks<"$.item[*].cc", holder<engine>>(ways::schema_message(std::vector<engine>{{11, true},
                                                                                             {22, true}}),
                                                    18, std::vector<std::uint32_t>{11, 22}));

} // namespace

TEST_CASE("a wildcard and a slice of cbor::schema give each element")
{
    const lot value = a_lot();
    const bytes message = encoded_by_schema(value);
    const std::size_t cars = place_of<"$.cars", lot, std::vector<car>>(message);
    using u32 = std::vector<std::uint32_t>;
    using u16 = std::vector<std::uint16_t>;
    using u8 = std::vector<std::uint8_t>;
    CHECK(walks<"$.cars[*]", lot>(message, cars, value.cars));
    CHECK(walks<"$.cars[*].weight", lot>(message, cars, u32{1100, 2200, 3300, 4400}));
    CHECK(walks<"$.cars.*.weight", lot>(message, cars, u32{1100, 2200, 3300, 4400}));
    CHECK(walks<"$.cars[1:3].weight", lot>(message, cars, u32{2200, 3300}));
    CHECK(walks<"$.cars[::3].weight", lot>(message, cars, u32{1100, 4400}));
    CHECK(walks<"$.cars[-1:].weight", lot>(message, cars, u32{4400}));
    CHECK(walks<"$.cars[2:1].weight", lot>(message, cars, u32{}));
    CHECK(walks<"$.cars[::0].weight", lot>(message, cars, u32{}));
    CHECK(walks<"$.cars[*].make", lot>(
        message, cars, std::vector<std::string_view>{"alpha", "be", "gamma, the long one", "d"}));
    CHECK(walks<"$.cars[*].engines[*].cc", lot>(message, cars, u32{16, 17, 18, 19, 20, 21}));
    CHECK(walks<"$.cars[*].engines[1:].cc", lot>(message, cars, u32{17, 20, 21}));
    CHECK(walks<"$.cars[*].sizes[*]", lot>(message, cars, u16{1, 2, 3, 9, 7, 8}));
    // An element that holds no such item gives no call.
    CHECK(walks<"$.cars[*].seats", lot>(message, cars, u8{4, 5}));
    CHECK(walks<"$.cars[*].sizes[1]", lot>(message, cars, u16{2, 8}));
    CHECK(walks<"$.cars[*].engines[-2].cc", lot>(message, cars, u32{16, 20}));
    CHECK(walks<"$.cars[{}].sizes[*]", lot>(message, place_of<"$.cars[3].sizes", lot, u16>(message),
                                            u16{7, 8}, -1));
    CHECK(walks<"$.ids[1:]", lot>(message, place_of<"$.ids", lot, std::array<std::uint8_t, 3>>(message),
                                  u8{8, 9}));
    CHECK(walks<"$.spare[*].cc", lot>(message, place_of<"$.spare", lot, std::array<engine, 2>>(message),
                                      u32{14, 15}));
    CHECK(walks<"$.numbers[*]", lot>(message, place_of<"$.numbers", lot, decltype(lot::numbers)>(message),
                                     u32{7, 8, 9}));
    CHECK(walks<"$.names[*]", lot>(message, place_of<"$.names", lot, decltype(lot::names)>(message),
                                   std::vector<std::string_view>{"first name", "", "third"}));
    CHECK(walks<"$.list[*]", lot>(message, place_of<"$.list", lot, decltype(lot::list)>(message),
                                  std::vector<std::int16_t>{-1, 2, 300}));
    CHECK(walk<"$.cars[{}].sizes[*]", lot, std::uint16_t>(true, message, 9).ec == errc::path_not_found);

    std::string makes;
    CHECK(at_path<"$.cars[*].make", lot>(std::span{message},
                                         [&](std::string_view make) { makes.append(make); }));
    CHECK(unverified_at_path<"$.cars[*].make", lot>(std::span{message},
                                                    [&](std::string_view make) { makes.append(make); }));
    CHECK(makes == "alphabegamma, the long onedalphabegamma, the long oned");
    int calls = 0;
    const auto throws_at_the_second = [&](std::uint32_t) {
        if (++calls == 2)
            throw std::runtime_error("from the function");
    };
    CHECK_THROWS_AS((std::ignore = at_path<"$.cars[*].weight", lot>(message, throws_at_the_second)),
                    std::runtime_error);
    CHECK(calls == 2);
}

TEST_CASE("a walk of cbor::schema ends at a wrong head and at an element that goes backward")
{
    using root = holder<car>;
    const std::size_t place = ways::place_in_the_struct<std::vector<car>>;
    const std::vector<car> cars{
        {"a", {{1, true}}, {}, {}, 11}, {"b", {{2, true}, {3, true}}, {}, {}, 22}, {"c", {}, {}, {}, 33}};
    const bytes message = ways::schema_message(cars);
    const auto entry = [](std::size_t offset) { return schema_item(static_cast<std::uint32_t>(offset)); };
    const auto items = [](const std::vector<std::uint32_t> &numbers) {
        std::vector<bytes> all;
        for (const std::uint32_t number : numbers)
            all.push_back(ways::encoded(number));
        return all;
    };
    const std::size_t first = place_of<"$.item[0]", root, car>(message);
    const std::size_t third = place_of<"$.item[2]", root, car>(message);
    const std::size_t place_of_the_second_entry = place + 1 + 5 + size_of_an_entry;

    const bytes with_a_wrong_head = changed(message, third, ways::encoded(true));
    CHECK(walk<"$.item[*].weight", root, std::uint32_t>(true, with_a_wrong_head) ==
          calls_of_a_walk{errc::incorrect_type, third, items({11, 22})});
    CHECK(walk<"$.item[*].weight", root, std::uint32_t>(false, with_a_wrong_head) ==
          calls_of_a_walk{errc{}, place, items({11, 22, 33})});
    const bytes backward = changed(message, place_of_the_second_entry, entry(first - place));
    const bytes past_the_end = changed(message, place_of_the_second_entry, entry(70000));
    // The entry of a member stands behind the tag, the head and the number of the car. A member starts behind
    // the entries.
    const std::size_t place_of_an_entry_of_a_member = first + size_of_a_tag + 1 + 5;
    const bytes inside_the_fixed_part = changed(message, place_of_an_entry_of_a_member, entry(4));
    for (const bool is_checked : {true, false}) {
        CHECK(walk<"$.item[*].weight", root, std::uint32_t>(is_checked, backward) ==
              calls_of_a_walk{errc::incorrect_type, place_of_the_second_entry, items({11})});
        const calls_of_a_walk outside =
            walk<"$.item[*].weight", root, std::uint32_t>(is_checked, past_the_end);
        CHECK(outside.ec == errc::unexpected_end);
        CHECK(outside.items == items({11}));
        CHECK(walk<"$.item[*].make", root, std::string_view>(is_checked, inside_the_fixed_part) ==
              calls_of_a_walk{errc::incorrect_type, place_of_an_entry_of_a_member, {}});
        // The greatest count of elements.
        const std::uint32_t greatest = std::numeric_limits<std::uint32_t>::max();
        CHECK_FALSE(walk<"$.item[*].weight", root, std::uint32_t>(
                        is_checked, changed(message, place + 1, entry(greatest)))
                        .ec == errc{});
        CHECK_FALSE(walk<"$.item[-1:].sizes[*]", root, std::uint16_t>(
                        is_checked, changed(message, place + 1, entry(greatest)))
                        .ec == errc{});
    }
    // The engines of the first car stand in the second car, so the second car starts before the end of that
    // read.
    const std::size_t engines_of_the_first =
        place_of<"$.item[0].engines", root, std::vector<engine>>(message);
    const std::size_t engines_of_the_second =
        place_of<"$.item[1].engines", root, std::vector<engine>>(message);
    const std::size_t place_of_the_entry = place_of_an_entry_of_a_member + size_of_an_entry;
    REQUIRE(changed(message, place_of_the_entry, entry(engines_of_the_first - first)) == message);
    const calls_of_a_walk r = walk<"$.item[*].engines[*].cc", root, std::uint32_t>(
        true, changed(message, place_of_the_entry, entry(engines_of_the_second - first)));
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.items == items({2, 3}));
}

namespace
{

template <class T> void a_walk_by_value_and_by_reference_give_the_same(const std::vector<T> &values)
{
    const bytes message = ways::schema_message(values);
    CHECK(walks<"$.item[*]", holder<T>>(message, ways::place_in_the_struct<std::vector<T>>, values));
    for (std::size_t at = 0; at < message.size(); ++at) {
        const bytes wrong = changed(message, at, {message[at] ^ std::byte{0xff}});
        for (const bool is_checked : {true, false})
            CHECK(walk<"$.item[*]", holder<T>, T>(is_checked, wrong) ==
                  walk<"$.item[*]", holder<T>, const T &>(is_checked, wrong));
    }
}
std::size_t calls_of_the_function = 0;
void count_an_item(of_eight_words)
{
    ++calls_of_the_function;
}

} // namespace

TEST_CASE("a function gets the same item as a value and as a reference, for every changed byte")
{
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    const std::int64_t least = std::numeric_limits<std::int64_t>::min();
    a_walk_by_value_and_by_reference_give_the_same<reading>(
        {{255, -128, 65535, -32768, 4294967295U, std::numeric_limits<std::int32_t>::min(), greatest, least,
          -0.0F, std::numeric_limits<double>::infinity(), true, kind::other, false},
         {1, -1, 2, -2, 3, -3, 4, -4, 1.5F, -2.25, false, kind::plain, true},
         {0, 127, 0, 32767, 0, std::numeric_limits<std::int32_t>::max(), 0,
          std::numeric_limits<std::int64_t>::max(), std::numeric_limits<float>::quiet_NaN(),
          std::numeric_limits<double>::denorm_min(), true, kind::plain, true}});
    a_walk_by_value_and_by_reference_give_the_same<small>({{1, -2, 3.5}, {greatest, -70000, -0.5}});
    a_walk_by_value_and_by_reference_give_the_same<named>({{"first", 1, 2, 3, 4}, {"", 5, 6, 7, 8}});
    const std::vector<of_eight_words> wide{{1, least, 2.5, 3, -4, true, 5, 6, 7, greatest},
                                           {8, -9, -1.25, 10, 11, true, 12, 13, 14, 15}};
    a_walk_by_value_and_by_reference_give_the_same(wide);
    std::vector<of_eight_words> by_a_generic_function;
    const bytes message = ways::schema_message(wide);
    CHECK(at_path<"$.item[*]", holder<of_eight_words>>(
        message, [&](const auto &item) { by_a_generic_function.push_back(item); }));
    CHECK(by_a_generic_function == wide);
    calls_of_the_function = 0;
    CHECK(at_path<"$.item[*]", holder<of_eight_words>>(message, count_an_item));
    CHECK(calls_of_the_function == wide.size());
}

namespace
{

// The member of the first of two structs gets the value. The bytes are then the message of `wanted`, and the
// second struct stays as it was. A cut is an error, and nothing was written.
template <cbor::path_expression path, class T, class V>
bool replaces(const T &from, const V &value, const T &wanted)
{
    const bytes one = encoded_by_schema(from);
    bytes two = ways::joined(one, one);
    V read{};
    const auto r = replace_at_path<path, T>(two, value);
    const auto place = at_path<path, T>(two, read).offset;
    if (!r || r.offset != place || read != value || two != ways::joined(encoded_by_schema(wanted), one))
        return false;
    for (std::size_t count = 0; count < one.size(); ++count) {
        bytes cut = the_first(count, one);
        const auto of_the_cut = replace_at_path<path, T>(cut, value);
        if (of_the_cut ? cut != the_first(count, encoded_by_schema(wanted))
                       : of_the_cut.ec != errc::unexpected_end || cut != the_first(count, one))
            return false;
    }
    return true;
}
template <cbor::path_expression path, class T, class V>
bool replaces_nothing(const bytes &message, const V &value, errc code, std::size_t place)
{
    bytes written = message;
    const auto r = replace_at_path<path, T>(written, value);
    return r.ec == code && r.offset == place && written == message;
}

} // namespace

TEST_CASE("replace_at_path writes one member and no other byte")
{
    using namespace std::chrono;
    const fixed_car value{7, -9, {1600, true}, {{{900, false}, {1100, true}}}, year{2020} / 2 / 29};
    fixed_car wanted = value;
    wanted.id = 65535;
    CHECK(replaces<"$.id">(value, std::uint16_t{65535}, wanted));
    wanted = value;
    wanted.stamp = 12;
    CHECK(replaces<"$.stamp">(value, std::int64_t{12}, wanted));
    wanted = value;
    wanted.motor = {2000, false};
    CHECK(replaces<"$.motor">(value, engine{2000, false}, wanted));
    wanted = value;
    wanted.spare[1].cc = 1;
    CHECK(replaces<"$.spare[1].cc">(value, std::uint32_t{1}, wanted));
    wanted = value;
    wanted.spare[0] = {3, true};
    CHECK(replaces<"$.spare[-2]">(value, engine{3, true}, wanted));
    lot of_dynamic_size = a_lot();
    of_dynamic_size.spare[1].turbo = true;
    CHECK(replaces<"$.spare[1].turbo">(a_lot(), true, of_dynamic_size));

    // Each head on the way is checked: the tag and the array of a struct, the array of a std::array and the
    // member itself.
    const bytes message = encoded_by_schema(value);
    const bytes of_true = ways::encoded(true);
    const std::size_t motor = place_of<"$.motor", fixed_car, engine>(message);
    const std::size_t spare = place_of<"$.spare", fixed_car, std::array<engine, 2>>(message);
    CHECK(replaces_nothing<"$.id", fixed_car>(changed(message, 0, of_true), std::uint16_t{1},
                                              errc::incorrect_type, 0));
    CHECK(replaces_nothing<"$.motor.turbo", fixed_car>(changed(message, motor, of_true), false,
                                                       errc::incorrect_type, motor));
    CHECK(replaces_nothing<"$.motor.turbo", fixed_car>(changed(message, motor + size_of_a_tag, of_true),
                                                       false, errc::incorrect_type, motor + size_of_a_tag));
    CHECK(replaces_nothing<"$.spare[1].cc", fixed_car>(changed(message, spare, of_true), std::uint32_t{1},
                                                       errc::incorrect_type, spare));
    CHECK(replaces_nothing<"$.cc", engine>(encoded_by_schema(other_engine{1.5F, true}), std::uint32_t{7},
                                           errc::incorrect_type, size_of_a_tag + 1));
    bytes other_member_is_wrong = changed(message, motor, of_true);
    CHECK(replace_at_path<"$.id", fixed_car>(other_member_is_wrong, std::uint16_t{1}));

    bytes written = message;
    CHECK_THROWS_AS((std::ignore = replace_at_path<"$.sold", fixed_car>(written, year{2021} / 2 / 30)),
                    std::invalid_argument);
    CHECK(written == message);
    std::vector<char> characters;
    cbor::schema::encode(characters, engine{1600, false});
    CHECK(replace_at_path<"$.turbo", engine>(characters, true));
    CHECK(replace_at_path<"$.cc", engine>(std::span{characters}, std::uint32_t{2000}));
    engine read{};
    CHECK(cbor::schema::decode(characters, read));
    CHECK(read == engine{2000, true});
}
