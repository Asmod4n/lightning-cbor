// A struct of cbor::structs is a map with the names of its members as keys, or an array of its members where
// CBOR_DEFINE_TYPE_ELEMENTS describes it. In cbor::schema both are the same array. A description gives a tag
// to a struct, to an enumeration and to a member (RFC 8949, section 3.4).
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{

struct engine {
    std::uint32_t cc;
    std::string fuel;
    bool turbo;
    bool operator==(const engine &) const = default;
};
struct car {
    std::string name;
    engine motor;
    std::optional<std::string> note;
    std::vector<std::string> tags;
    bool operator==(const car &) const = default;
};
struct every_scalar {
    std::uint64_t a;
    std::int8_t b;
    std::int64_t c;
    bool d;
    std::nullptr_t e;
    float f;
    double g;
    bool operator==(const every_scalar &) const = default;
};
struct only_b {
    std::string b;
    bool operator==(const only_b &) const = default;
};
struct views {
    std::string_view text;
    std::span<const std::byte> bytes;
};

// Structs with a tag that must come, with an optional tag and with none.
struct point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const point &) const = default;
};
struct any_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const any_point &) const = default;
};
struct plain_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const plain_point &) const = default;
};
struct shape {
    point origin;
    std::vector<point> corners;
    std::map<std::string, point> named;
    std::optional<point> centre;
    bool operator==(const shape &) const = default;
};
enum class colour : std::uint8_t { red = 1, green = 2, blue = 200 };
enum class level : std::int16_t { low = -5, high = 300 };
enum class shade : std::uint8_t { light = 1, dark = 200 };
struct canvas {
    colour fill = colour::red;
    std::vector<colour> palette;
    std::optional<colour> border;
    bool operator==(const canvas &) const = default;
};

// Each member of `message` has an entry with a tag. `message_by_hand` writes the same tags as a
// cbor::tagged_item.
struct part {
    std::string text;
    bool operator==(const part &) const = default;
};
struct message {
    std::uint32_t id = 0;
    part inner;
    std::optional<std::string> note;
    part bare;
    colour hue = colour::red;
    std::string plain;
    bool operator==(const message &) const = default;
};
template <class Id, class Note> struct message_by_hand {
    Id id;
    cbor::tagged_item<cbor::tagged_item<std::map<std::string, std::string>, 3730>, 3733> inner;
    std::optional<Note> note;
    std::map<std::string, std::string> bare;
    std::uint8_t hue = 0;
    std::string plain;
};
// The least size of this struct counts no tag that cbor::untagged takes away.
struct small {
    part empty;
    std::uint8_t zero = 0;
    bool operator==(const small &) const = default;
};

// COSE_Sign1 of RFC 9052, section 4.2, comes with tag 18 or with no tag. The Sig_structure of section 4.4 has
// no tag.
struct cose_sign1 {
    ways::bytes protected_header;
    std::map<std::int64_t, ways::bytes> unprotected_header;
    std::optional<ways::bytes> payload;
    ways::bytes signature;
    bool operator==(const cose_sign1 &) const = default;
};
struct sig_structure {
    std::string context;
    ways::bytes body_protected;
    ways::bytes external_aad;
    ways::bytes payload;
    bool operator==(const sig_structure &) const = default;
};
struct in_another_order {
    std::uint32_t first = 0;
    std::string second;
    bool operator==(const in_another_order &) const = default;
};
struct signed_message {
    std::optional<ways::bytes> payload;
    part header;
    bool operator==(const signed_message &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(point, 1703);
CBOR_DEFINE_TYPE(any_point, cbor::optional_tag{3701});
CBOR_DEFINE_TYPE(shape, 70000);
CBOR_DEFINE_TYPE(colour, 3501);
CBOR_DEFINE_TYPE(level, 70001);
CBOR_DEFINE_TYPE(shade, cbor::optional_tag{3702});
CBOR_DEFINE_TYPE(canvas, 3503);
CBOR_DEFINE_TYPE(part, 3730);
CBOR_DEFINE_TYPE_MEMBERS(message, 3735, (id, 3732), (inner, 3733), (note, cbor::optional_tag{3734}),
                         (bare, cbor::untagged), (hue, cbor::untagged), plain);
template <class Id, class Note> struct cbor::describe_members<message_by_hand<Id, Note>> {
    static constexpr std::uint64_t tag{3735};
};
CBOR_DEFINE_TYPE_MEMBERS(small, cbor::untagged, (empty, cbor::untagged), (zero, 3737));
CBOR_DEFINE_TYPE_ELEMENTS(cose_sign1, cbor::optional_tag{18}, protected_header, unprotected_header, payload,
                          signature);
CBOR_DEFINE_TYPE_ELEMENTS(sig_structure, cbor::untagged, context, body_protected, external_aad, payload);
CBOR_DEFINE_TYPE_ELEMENTS(in_another_order, 3720, second, first);
CBOR_DEFINE_TYPE_ELEMENTS(signed_message, cbor::untagged, (payload, 3736), (header, cbor::untagged));
namespace
{

using cbor::errc;
using cbor::tagged_item;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using map_of_texts = std::map<std::string, std::string>;
using map_of_numbers = std::map<std::string, std::int32_t>;
constexpr std::size_t size_of_a_tag = 3;

static_assert(holds_at_compile_time(in_another_order{7, "seven"}));
static_assert(holds_at_compile_time(any_point{1, -2}));

// The head of a map of so many pairs: one byte up to 23 pairs, and five bytes from 65536 (RFC 8949, section
// 3).
bytes head_of_a_map(std::size_t pairs)
{
    std::map<std::size_t, bool> value;
    for (std::size_t i = 0; i < pairs; ++i)
        value.emplace(i, false);
    return ways::the_first(pairs < 24 ? 1 : 5, encoded(value));
}

} // namespace

TEST_CASE("a struct is the map of its members and comes back")
{
    const car with_a_note{"a car", {1600, "petrol", true}, "a note", {"red", "fast"}};
    every_way_of_structs(with_a_note);
    every_way_of_structs(car{"a car", {1600, "petrol", true}, std::nullopt, {}}, with_a_note);
    using numbers = std::numeric_limits<std::int64_t>;
    every_way_of_structs(every_scalar{std::numeric_limits<std::uint64_t>::max(), -128, numbers::min(), true,
                                      nullptr, 1.5F, 1.1});
    every_way_of_structs(every_scalar{});
    CHECK(every_way_of_structs(plain_point{3, -4}) == encoded(map_of_numbers{{"x", 3}, {"y", -4}}));
}

TEST_CASE("a struct passes a key that no member has, and refuses a missing and a repeated one")
{
    structs_read(encoded(map_of_texts{{"a", "A"}, {"b", "B"}, {"c", "C"}}), only_b{"B"});
    structs_refuse<only_b>(encoded(map_of_texts{{"a", "A"}, {"c", "C"}}), errc::key_not_found, 0, {"before"});
    const bytes two = encoded(map_of_texts{{"b", "B"}, {"c", "C"}});
    const std::size_t size_of_a_pair = 4;
    const bytes first_pair(two.begin() + 1, two.begin() + 1 + size_of_a_pair);
    structs_refuse<only_b>(ways::changed(two, 1 + size_of_a_pair, first_pair), errc::duplicate_key,
                           1 + size_of_a_pair, {"before"});
    // The error of a member stands at its item, behind the head, the key "a", its number and the key "b".
    structs_refuse<only_b>(encoded(std::map<std::string, std::uint8_t>{{"a", 1}, {"b", 2}}),
                           errc::incorrect_type, 1 + 2 + 1 + 2);
    structs_refuse<only_b>(encoded(std::vector<std::string>{"b", "B"}), errc::incorrect_type, 0);
}

// A peer may send a key of any type, and a value of any type under it.
TEST_CASE("a struct passes a pair of any type, and each cut inside such a pair is the end of the bytes")
{
    bytes whole = head_of_a_map(10);
    const auto add = [&](const auto &item) { whole = joined(whole, encoded(item), encoded(item)); };
    add(std::uint64_t{70000});
    add(std::int64_t{-5});
    add(bytes{std::byte{1}, std::byte{2}});
    add(std::vector<std::string>{"a", "bc"});
    add(std::vector<std::vector<std::string>>{{"a"}, {}, {"b", "c"}});
    add(map_of_numbers{{"x", 1}, {"y", -2}});
    add(tagged_item<std::string, 40000>{"tagged"});
    add(true);
    add(1.5);
    whole = joined(whole, encoded(std::string{"b"}), encoded(std::string{"c"}));
    structs_read(whole, only_b{"c"});
    for (std::size_t count = 0; count < whole.size(); ++count)
        structs_refuse<only_b>(ways::the_first(count, whole), errc::unexpected_end, count, {"before"});

    // A key and a map that claim 70000 items, and the message ends behind their head.
    const bytes head_of_an_array = ways::the_first(5, encoded(std::vector<std::string>(70000)));
    structs_refuse<only_b>(joined(head_of_a_map(1), head_of_a_map(70000)), errc::unexpected_end, 6,
                           {"before"});
    structs_refuse<only_b>(joined(head_of_a_map(1), head_of_an_array), errc::unexpected_end, 6, {"before"});
    structs_refuse<only_b>(head_of_a_map(70000), errc::unexpected_end, 5, {"before"});
}

// RFC 8949, section 3.3: null is the simple value 22. As a member of a struct an empty std::optional has no
// key.
TEST_CASE("an empty optional is null, and as a member of a struct it has no key")
{
    using number = std::optional<std::uint16_t>;
    CHECK(every_way_but_replace(number{}, 7) == encoded(nullptr));
    CHECK(every_way_but_replace(number{7}) == encoded(7));
    CHECK(every_way_but_replace(std::optional<std::string>{"text"}) == encoded(std::string{"text"}));
    every_way_but_replace(std::optional<std::string>{}, "before");
    every_way_but_replace(
        std::tuple<bool, std::optional<double>, std::optional<std::string>>{true, std::nullopt, "x"});
    every_way_but_replace(std::map<std::string, std::optional<std::int32_t>>{{"a", 1}, {"b", std::nullopt}});
    every_way_but_replace(std::optional<std::array<std::uint32_t, 3>>{{7, 8, 9}});
    every_way_but_replace(std::optional<std::vector<std::uint16_t>>{{1, 2}});
    every_way_but_replace(tagged_item<number, 3000>{std::nullopt}, {number{7}});
    structs_refuse<number>(encoded(std::string{"text"}), errc::incorrect_type, 0, 7);
    structs_refuse<std::optional<only_b>>(encoded(std::map<std::string, std::uint8_t>{{"b", 7}}),
                                          errc::incorrect_type, 3);
    const std::size_t place = ways::place_in_the_struct<number>;
    schema_refuses<number>(ways::changed(schema_message(number{7}), place, encoded(true)),
                           errc::incorrect_type, place);

    // Other libraries write an empty member as a key with null.
    const engine motor{1600, "petrol", true};
    const car without{"a car", motor, std::nullopt, {}};
    const bytes of_three = encoded(without);
    const bytes with_null = joined(head_of_a_map(4), encoded(std::string{"note"}), encoded(nullptr),
                                   std::span{of_three}.subspan(1));
    structs_read(with_null, without);
}

TEST_CASE("a struct with a tag is the tag and then its map, and refuses another tag")
{
    const bytes plain = encoded(map_of_numbers{{"x", 3}, {"y", -4}});
    const bytes tagged = every_way(point{3, -4}, {9, 9});
    CHECK(tagged == encoded(tagged_item<map_of_numbers, 1703>{{{"x", 3}, {"y", -4}}}));
    CHECK(tagged == joined(ways::the_first(size_of_a_tag, tagged), plain));
    const bytes with_another_tag = encoded(tagged_item<map_of_numbers, 1704>{{{"x", 3}, {"y", -4}}});
    structs_refuse<point>(with_another_tag, errc::incorrect_type, 0, {9, 9});
    structs_refuse<point>(plain, errc::incorrect_type, 0, {9, 9});
    structs_refuse<plain_point>(tagged, errc::incorrect_type, 0, {9, 9});
    structs_refuse<point>(joined(ways::the_first(size_of_a_tag, tagged), encoded(1)), errc::incorrect_type,
                          size_of_a_tag, {9, 9});
    schema_refuses<point>(schema_message(any_point{3, -4}), errc::incorrect_type, 6);

    // An optional tag is written, and the item is read with it and with no tag.
    CHECK(every_way(any_point{3, -4}) == encoded(tagged_item<map_of_numbers, 3701>{{{"x", 3}, {"y", -4}}}));
    structs_read(plain, any_point{3, -4});
    structs_refuse<any_point>(with_another_tag, errc::incorrect_type, 0, {9, 9});

    const shape value{{1, -2}, {{3, 4}, {5, 6}}, {{"a", {7, 8}}, {"b", {9, 10}}}, point{11, 12}};
    every_way_but_replace(value);
    every_way_but_replace(shape{}, value);
    structs_refuse<std::vector<point>>(encoded(std::vector<any_point>{{1, 2}}), errc::incorrect_type, 1,
                                       {{3, 4}});
}

TEST_CASE("an enumeration with a tag is the tag and then the number of its underlying type")
{
    CHECK(every_way_of_structs(colour::blue, colour::red) == encoded(tagged_item<std::uint8_t, 3501>{200}));
    CHECK(every_way_of_structs(level::low) == encoded(tagged_item<std::int16_t, 70001>{-5}));
    every_way_of_structs(level::high);
    const canvas value{colour::blue, {colour::red, colour::green}, colour::green};
    every_way_of_structs(value);
    every_way_of_structs(canvas{}, value);
    structs_refuse<colour>(encoded(std::uint8_t{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint8_t, 3504>{2}), errc::incorrect_type, 0, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::string, 3501>{"red"}), errc::incorrect_type,
                           size_of_a_tag, colour::red);
    structs_refuse<colour>(encoded(tagged_item<std::uint16_t, 3501>{256}), errc::result_out_of_range,
                           size_of_a_tag, colour::red);
    CHECK(every_way_of_structs(shade::dark) == encoded(tagged_item<std::uint8_t, 3702>{200}));
    structs_read(encoded(std::uint8_t{200}), shade::dark);
    structs_refuse<shade>(encoded(tagged_item<std::uint8_t, 3704>{2}), errc::incorrect_type, 0, shade::dark);
}

TEST_CASE("a tagged item is its tag and its content, also around another tagged item")
{
    using number = tagged_item<std::uint16_t, 40000>;
    using nested = tagged_item<tagged_item<std::string, 40000>, 40001>;
    using code = tagged_item<std::string, cbor::optional_tag{3703}>;
    const bytes written = every_way(number{513}, {7});
    CHECK(written == joined(ways::the_first(size_of_a_tag, written), encoded(513)));
    every_way_but_replace(nested{{"inside"}}, {{"before"}});
    every_way_but_replace(tagged_item<std::vector<std::uint16_t>, 40000>{{1, 2}});
    structs_refuse<tagged_item<std::uint16_t, 40001>>(written, errc::incorrect_type, 0, {7});
    structs_refuse<std::uint16_t>(written, errc::incorrect_type, 0, 7);
    structs_refuse<tagged_item<std::string, 40001>>(encoded(nested{{"inside"}}), errc::incorrect_type,
                                                    size_of_a_tag);
    CHECK(every_way_but_replace(code{"a code"}) == encoded(tagged_item<std::string, 3703>{"a code"}));
    structs_read(encoded(std::string{"a code"}), code{"a code"});
    structs_refuse<code>(encoded(tagged_item<std::string, 3704>{"x"}), errc::incorrect_type, 0, {"before"});
    using text = tagged_item<std::string, 40000>;
    schema_refuses<text>(schema_message(tagged_item<std::string, 40001>{"a text"}), errc::incorrect_type,
                         ways::place_in_the_struct<text>);
}

TEST_CASE("a tuple and a pair are the array of their items")
{
    using numbers_and_text =
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::string>;
    static_assert(
        holds_at_compile_time(std::tuple<std::uint8_t, std::pair<bool, std::int16_t>>{200, {true, -2}}));
    const numbers_and_text value{7, {"inside", {false, -300}}, "after"};
    const bytes written = every_way_but_replace(value);
    CHECK(every_way(std::tuple<>{}) == encoded(std::vector<std::string>{}));
    CHECK(every_way_but_replace(std::pair<std::string, std::string>{"a", "bc"}) ==
          encoded(std::vector<std::string>{"a", "bc"}));
    every_way(std::pair<std::uint16_t, double>{640, 1.5});
    every_way_but_replace(std::vector<std::pair<std::int32_t, std::string>>{{1, "one"}, {-2, "two"}});
    every_way_but_replace(
        std::map<std::string, std::tuple<std::uint8_t, bool>>{{"x", {1, true}}, {"y", {2, false}}});
    structs_refuse<std::tuple<std::string>>(encoded(std::vector<std::string>{"a", "bc"}),
                                            errc::incorrect_type, 0, {"before"});
    structs_refuse<std::tuple<std::string, std::string, std::string>>(
        encoded(std::vector<std::string>{"a", "bc"}), errc::incorrect_type, 0);
    // The bool stands behind the heads of the arrays, the number 7 and the text "inside".
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<std::string, std::int16_t>>, std::string>>(
        written, errc::incorrect_type, 1 + 1 + 1 + 7 + 1);
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::uint8_t>>(
        written, errc::incorrect_type, written.size() - encoded(std::string{"after"}).size());
}

TEST_CASE("a struct with elements is the array of its members in the listed order")
{
    using as_a_tuple = std::tuple<bytes, std::map<std::int64_t, bytes>, std::optional<bytes>, bytes>;
    const cose_sign1 attached{
        bytes(3, std::byte{1}), {{4, bytes(8, std::byte{0x31})}}, bytes(100, std::byte{0x55}), bytes(64)};
    cose_sign1 detached = attached;
    detached.payload.reset();
    for (const cose_sign1 &value : {attached, detached}) {
        const as_a_tuple same{value.protected_header, value.unprotected_header, value.payload,
                              value.signature};
        CHECK(every_way_but_replace(value, attached) == encoded(tagged_item<as_a_tuple, 18>{same}));
        structs_read(encoded(same), value);
    }
    const sig_structure to_be_signed{"Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}};
    CHECK(every_way_of_structs(to_be_signed, {"before", {}, {}, {}}) ==
          encoded(std::tuple<std::string, bytes, bytes, bytes>{
              "Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}}));

    CHECK(every_way_but_replace(in_another_order{7, "seven"}) ==
          encoded(tagged_item<std::tuple<std::string, std::uint32_t>, 3720>{{"seven", 7}}));
    structs_refuse<in_another_order>(encoded(tagged_item<std::tuple<std::string>, 3720>{{"seven"}}),
                                     errc::incorrect_type, size_of_a_tag);
    structs_refuse<in_another_order>(
        encoded(tagged_item<std::tuple<std::string, int, bool>, 3720>{{"seven", 7, true}}),
        errc::incorrect_type, size_of_a_tag);
    structs_refuse<in_another_order>(encoded(tagged_item<map_of_numbers, 3720>{{{"first", 7}}}),
                                     errc::incorrect_type, size_of_a_tag);

    // An empty element is null with no tag.
    const map_of_texts header{{"text", "h"}};
    using tagged_payload = tagged_item<bytes, 3736>;
    CHECK(every_way_of_structs(signed_message{std::nullopt, {"h"}}, {bytes(1), {}}) ==
          encoded(std::tuple{nullptr, header}));
    CHECK(every_way_of_structs(signed_message{bytes(3), {"h"}}) ==
          encoded(std::tuple{tagged_payload{bytes(3)}, header}));
}

TEST_CASE("an entry gives a member its tag, outside the tag of its type, or takes the tag of its type away")
{
    using number = tagged_item<std::uint32_t, 3732>;
    using note = tagged_item<std::string, 3734>;
    const auto by_hand = []<class Id, class Note>(const Id &id, const Note &a_note) {
        return message_by_hand<Id, Note>{id, {{{{"text", "inner"}}}}, a_note, {{"text", "bare"}}, 2, "plain"};
    };
    const message value{7, {"inner"}, "note", {"bare"}, colour::green, "plain"};
    message without = value;
    without.note.reset();
    CHECK(every_way_of_structs(value) == encoded(by_hand(number{7}, note{"note"})));
    auto same_without = by_hand(number{7}, note{});
    same_without.note.reset();
    CHECK(every_way_of_structs(without, value) == encoded(same_without));
    structs_read(encoded(by_hand(number{7}, std::string{"note"})), value);
    // The tag of `id` must come. Its item stands behind the tag, the head and the key "id", which is the
    // shortest key.
    structs_refuse<message>(encoded(by_hand(std::uint32_t{7}, note{"note"})), errc::incorrect_type,
                            size_of_a_tag + 1 + 3);
    // Structs of the least size pass the check of a count.
    every_way_of_structs(std::vector<small>(1000));
}

// The declaration of decode says that it reads the first item and gives the place behind it.
TEST_CASE("items one after another are read one by one, and a value can own its bytes")
{
    const shape first{{1, -2}, {{3, 4}}, {}, std::nullopt};
    const shape second{{5, 6}, {}, {{"a", {7, 8}}}, point{9, 9}};
    shape read;
    const auto reads = [&](const shape &expected, const cbor::decode_result &r, std::size_t size) {
        return ways::is_a_success(r) && r.offset == size && read == expected;
    };
    bytes both = encoded(first);
    const std::size_t end_of_the_first = both.size();
    cbor::structs::encode(both, second);
    CHECK(reads(first, cbor::structs::decode(both, read), end_of_the_first));
    CHECK(reads(second, cbor::structs::decode(std::span{both}.subspan(end_of_the_first), read),
                both.size() - end_of_the_first));

    bytes messages = ways::encoded_by_schema(first);
    const std::size_t end = messages.size();
    cbor::schema::encode(messages, second);
    CHECK(reads(first, cbor::schema::decode(messages, read), end));
    CHECK(reads(second, cbor::schema::decode(std::span{messages}.subspan(end), read), messages.size() - end));

    cbor::owning<shape> owner;
    CHECK(cbor::structs::decode(encoded(second), owner));
    CHECK(*owner == second);

    const bytes some_bytes(3, std::byte{9});
    const bytes with_views = encoded(views{"a view", some_bytes});
    views view{};
    REQUIRE(cbor::structs::decode(with_views, view));
    CHECK(view.text == "a view");
    CHECK(std::ranges::equal(view.bytes, some_bytes));
    CHECK(view.bytes.data() == std::span{with_views}.last(3).data());
}

namespace described
{

// A class that is no aggregate. The description does not name `cache`, so a read leaves it as it was.
class person
{
    int cache = 5;

  public:
    std::uint32_t id = 0;
    std::string name;
    std::optional<std::string> town;
    person() = default;
    person(std::uint32_t id_of_the_person, std::string name_of_the_person, int cached)
        : cache{cached}, id{id_of_the_person}, name{std::move(name_of_the_person)}
    {
    }
    int cached() const { return cache; }
    bool operator==(const person &other) const
    {
        return id == other.id && name == other.name && town == other.town;
    }
};
struct person_as_an_aggregate {
    std::uint32_t id;
    std::string name;
    std::optional<std::string> town;
};
class reading
{
  public:
    std::uint64_t first = 0;
    std::uint64_t kept_by_the_class = 77;
    std::uint64_t second = 0;
    reading() = default;
    reading(std::uint64_t one, std::uint64_t two) : first{one}, second{two} {}
    bool operator==(const reading &) const = default;
};
struct reading_as_an_aggregate {
    std::uint64_t second;
    std::uint64_t first;
};
struct base {
    int of_the_base = 3;
};
struct with_a_base : base {
    std::uint8_t own = 0;
    bool operator==(const with_a_base &other) const { return own == other.own; }
};
// An aggregate with a list writes the members of the list only.
struct partly_hidden {
    std::uint8_t own;
    std::uint8_t hidden;
};
template <class T> struct crate {
    T inside{};
    crate() = default;
    explicit crate(T value) : inside{std::move(value)} {}
    bool operator==(const crate &) const = default;
};

} // namespace described
CBOR_DEFINE_TYPE_MEMBERS(described::person, 2001, town, name, id);
CBOR_DEFINE_TYPE(described::person_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::reading, 2001, second, first);
CBOR_DEFINE_TYPE(described::reading_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_base, 2001, own);
CBOR_DEFINE_TYPE_MEMBERS(described::partly_hidden, 2001, own);
CBOR_DEFINE_TYPE_MEMBERS(described::crate<std::uint8_t>, 2001, inside);
// A description by hand can hold for every instance of a template and can give a member another name.
template <class T> struct cbor::describe_members<described::crate<T>> {
    static constexpr std::uint64_t tag{2001};
    static constexpr std::tuple pointers{&described::crate<T>::inside};
    static constexpr std::array<std::string_view, 1> names{"another name"};
};

TEST_CASE("a described class is written and read as the aggregate with the members of its list")
{
    using namespace described;
    using map_of_one = std::map<std::string, std::uint8_t>;
    CHECK(every_way_but_replace(person{7, "Ada", 1}) ==
          encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(every_way(with_a_base{{}, 4}) == encoded(tagged_item<map_of_one, 2001>{{{"own", 4}}}));
    CHECK(encoded(partly_hidden{4, 9}) == encoded(with_a_base{{}, 4}));
    CHECK(every_way(crate<std::uint8_t>{3}) == encoded(tagged_item<map_of_one, 2001>{{{"inside", 3}}}));
    CHECK(every_way_but_replace(crate<std::string>{"s"}) ==
          encoded(tagged_item<map_of_texts, 2001>{{{"another name", "s"}}}));
    CHECK(every_way(reading{1, 2}) == encoded(reading_as_an_aggregate{2, 1}));
    CHECK(ways::encoded_by_schema(reading{1, 2}) == ways::encoded_by_schema(reading_as_an_aggregate{2, 1}));
    every_way_but_replace(std::vector<person>{{1, "a", 0}, {2, "b", 0}});
    every_way_but_replace(std::optional<person>{{3, "c", 0}});
    // Longer than the loop that handles many elements at once.
    every_way_but_replace(std::vector<reading>(100, {1, 1000}));

    person a_person{1, "before", 42};
    CHECK(cbor::structs::decode(encoded(person{7, "Ada", 1}), a_person));
    CHECK(a_person.cached() == 42);
    CHECK(cbor::schema::decode(ways::encoded_by_schema(person{8, "Ada", 1}), a_person));
    CHECK(a_person.id == 8);
    CHECK(a_person.cached() == 42);
    partly_hidden read{0, 8};
    CHECK(cbor::structs::decode(encoded(partly_hidden{4, 9}), read));
    CHECK(read.own == 4);
    CHECK(read.hidden == 8);
}
