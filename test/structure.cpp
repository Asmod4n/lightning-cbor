#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct engine {
    std::uint32_t cc;
    std::string_view fuel;
    bool turbo;
    constexpr bool operator==(const engine &) const = default;
};

struct car {
    std::string_view name;
    engine motor;
    std::optional<std::string_view> note;
    std::vector<std::string_view> tags;
    constexpr bool operator==(const car &) const = default;
};

// The members stand in the reverse of the order of their keys, so a write in the order of the members would
// not give the bytes of the RFC.
struct five_texts {
    std::string_view e, d, c, b, a;
};

struct only_c {
    std::string_view c;
};

struct with_a_key_that_is_missing {
    std::string_view a;
    std::string_view z;
};

struct b_is_a_text {
    std::string_view b;
};

// The compiler runs the round trip of a nested struct and every cut of its bytes. No cut reads outside the
// bytes, or the static_assert would not be a constant expression.
constexpr bool a_struct_comes_back_and_every_cut_fails()
{
    // g++-16 refuses a const object here: it reports a write to a const std::vector while it builds the
    // member at compile time.
    car value{"a car", {1600, "petrol", true}, std::nullopt, {"red", "fast"}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, value);
    car decoded{};
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || decoded != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        car cut = value;
        auto failed = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || cut != car{})
            return false;
    }
    return true;
}
static_assert(a_struct_comes_back_and_every_cut_fails());

const example &the_example(std::string_view diagnostic)
{
    static const std::vector<example> examples = examples_of_appendix_a();
    for (const example &row : examples)
        if (row.diagnostic == diagnostic)
            return row;
    FAIL("RFC 8949 Appendix A has no example ", diagnostic);
    return examples.front();
}

const std::string_view map_of_five = "{\"a\": \"A\", \"b\": \"B\", \"c\": \"C\", \"d\": \"D\", \"e\": \"E\"}";

}

// The map of five texts of RFC 8949 Appendix A is a struct of five members. The read maps each key to the
// member of that name. The write must give the bytes of the RFC, so the keys must come out in the order of
// section 4.2.1 and not in the order of the members.
TEST_CASE("a struct reads and writes the map of five texts of RFC 8949 Appendix A")
{
    const example &row = the_example(map_of_five);
    five_texts value{};
    auto r = cbor::structs::decode(row.encoded, value);
    CHECK(r);
    CHECK(r.offset == row.encoded.size());
    CHECK(value.a == "A");
    CHECK(value.c == "C");
    CHECK(value.e == "E");

    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    CHECK(written == row.encoded);
}

// The declaration says what a read does with a key that no member has, with a member that no key has, and
// with a key that comes twice.
TEST_CASE("a struct ignores an unknown key and refuses a missing and a repeated one")
{
    const example &row = the_example(map_of_five);

    SUBCASE("a key that no member has is skipped")
    {
        only_c value{};
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(value.c == "C");
    }
    SUBCASE("a member that no key has is an error at the map")
    {
        with_a_key_that_is_missing value{"set before the call", "set before the call"};
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::key_not_found);
        CHECK(r.offset == 0);
        CHECK(value.a.empty());
    }
    SUBCASE("a key that comes twice is an error at the second key")
    {
        std::vector<std::byte> twice;
        cbor::structs::encode(twice, std::map<std::string_view, std::string_view>{{"c", "C"}, {"d", "D"}});
        // Each pair is four bytes: a head and one byte for the key and for the value. The second pair
        // becomes a copy of the first, so the head still says two pairs.
        const std::size_t size_of_the_head = 1;
        const std::size_t size_of_a_pair = 4;
        std::ranges::copy(std::span{twice}.subspan(size_of_the_head, size_of_a_pair),
                          twice.begin() + static_cast<std::ptrdiff_t>(size_of_the_head + size_of_a_pair));
        only_c value{};
        auto r = cbor::structs::decode(twice, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::duplicate_key);
        CHECK(r.offset == size_of_the_head + size_of_a_pair);
    }
    SUBCASE("an error inside a member is reported at the member")
    {
        const example &b_is_an_array = the_example("{\"a\": 1, \"b\": [2, 3]}");
        b_is_a_text value{};
        auto r = cbor::structs::decode(b_is_an_array.encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
        // The array is the last item: its head and two integers of one byte.
        CHECK(r.offset == b_is_an_array.encoded.size() - 3);
    }
}

// A member that is a std::optional may be absent on the wire, and an empty one is not written.
TEST_CASE("an optional member may be absent and is not written when it is empty")
{
    const car with_a_note{"a car", {1600, "petrol", true}, "a note", {"red"}};
    car without_a_note = with_a_note;
    without_a_note.note.reset();

    std::vector<std::byte> longer;
    cbor::structs::encode(longer, with_a_note);
    std::vector<std::byte> shorter;
    cbor::structs::encode(shorter, without_a_note);
    CHECK(shorter.size() < longer.size());

    car first{};
    auto with = cbor::structs::decode(longer, first);
    CHECK(with);
    CHECK(first == with_a_note);
    car second = with_a_note;
    auto without = cbor::structs::decode(shorter, second);
    CHECK(without);
    CHECK(second == without_a_note);
}

// A path reads a struct as it reads any other value, and a path reaches into a struct that was written.
TEST_CASE("a path reads a struct and reaches a member of a written struct")
{
    const example &row = the_example("[\"a\", {\"b\": \"c\"}]");
    b_is_a_text inner{};
    auto whole = cbor::structs::at_path<"$[1]">(row.encoded, inner);
    CHECK(whole);
    CHECK(inner.b == "c");

    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, car{"a car", {1600, "petrol", true}, std::nullopt, {"red", "fast"}});
    std::uint32_t cc = 0;
    auto member = cbor::structs::at_path<"$.motor.cc">(encoded, cc);
    CHECK(member);
    CHECK(cc == 1600);
    engine motor{};
    auto nested = cbor::structs::at_path<"$.motor">(encoded, motor);
    CHECK(nested);
    CHECK(motor == engine{1600, "petrol", true});
}

namespace their
{
// A type of another author: this file does not change it, and names its tag from outside.
struct point {
    std::int32_t x;
    std::int32_t y;
    constexpr bool operator==(const point &) const = default;
};
}
CBOR_DEFINE_TYPE(their::point, 1703);

namespace
{

struct point_with_a_member_tag {
    std::int32_t x;
    std::int32_t y;
    constexpr bool operator==(const point_with_a_member_tag &) const = default;
};
struct point_with_another_tag {
    std::int32_t x;
    std::int32_t y;
};
struct point_with_no_tag {
    std::int32_t x;
    std::int32_t y;
    constexpr bool operator==(const point_with_no_tag &) const = default;
};
// A tagged struct inside each container that holds a struct, and inside a struct with a tag of its own.
struct shape {
    their::point origin;
    std::vector<their::point> corners;
    std::map<std::string, their::point> named;
    std::optional<their::point> centre;
    constexpr bool operator==(const shape &) const = default;
};
using a_tagged_number = cbor::tagged_item<std::uint16_t, 40000>;
using a_tag_around_a_tag = cbor::tagged_item<cbor::tagged_item<std::string, 40000>, 40001>;

}
CBOR_DEFINE_TYPE(point_with_a_member_tag, 1703);
CBOR_DEFINE_TYPE(point_with_another_tag, 1704);
CBOR_DEFINE_TYPE(shape, 70000);

// Two structs with the same members and the same tag number give the same bytes, whatever namespace holds
// them. The bytes are the tag and then the map that the same struct with no tag gives:
// the read of a cbor::tagged_item of that plain struct is not allowed, so the map is read as a std::map.
TEST_CASE("a struct that names a tag is written as the tag and then its map, in each way of naming")
{
    std::vector<std::byte> from_outside, by_member, plain;
    cbor::structs::encode(from_outside, their::point{3, -4});
    cbor::structs::encode(by_member, point_with_a_member_tag{3, -4});
    cbor::structs::encode(plain, point_with_no_tag{3, -4});
    CHECK(from_outside == by_member);

    cbor::tagged_item<std::map<std::string, std::int32_t>, 1703> as_a_map{};
    auto r = cbor::structs::decode(from_outside, as_a_map);
    CHECK(r);
    CHECK(as_a_map.content == std::map<std::string, std::int32_t>{{"x", 3}, {"y", -4}});
    // Tag 1703 has a head of three bytes (RFC 8949, section 3): the initial byte and a uint16.
    const std::size_t size_of_the_tag_head = 3;
    REQUIRE(from_outside.size() == size_of_the_tag_head + plain.size());
    CHECK(std::ranges::equal(std::span{from_outside}.subspan(size_of_the_tag_head), plain));

    their::point back{};
    auto read = cbor::structs::decode(from_outside, back);
    CHECK(read);
    CHECK(read.offset == from_outside.size());
    CHECK(back == their::point{3, -4});
}

// A tag says which type the bytes hold. The read refuses another tag, a missing tag and a tag that the type
// does not name, each at the first byte, and the value holds T{} then.
TEST_CASE("a struct refuses the bytes of another tag, of no tag, and a tag that it does not name")
{
    std::vector<std::byte> tagged, with_another_tag, plain;
    cbor::structs::encode(tagged, their::point{3, -4});
    cbor::structs::encode(with_another_tag, point_with_another_tag{3, -4});
    cbor::structs::encode(plain, point_with_no_tag{3, -4});

    their::point value{9, 9};
    auto another = cbor::structs::decode(with_another_tag, value);
    CHECK_FALSE(another);
    CHECK(another.ec == cbor::errc::incorrect_type);
    CHECK(another.offset == 0);
    CHECK(value == their::point{});

    value = {9, 9};
    auto missing = cbor::structs::decode(plain, value);
    CHECK_FALSE(missing);
    CHECK(missing.ec == cbor::errc::incorrect_type);
    CHECK(missing.offset == 0);
    CHECK(value == their::point{});

    point_with_no_tag untagged{9, 9};
    auto unexpected = cbor::structs::decode(tagged, untagged);
    CHECK_FALSE(unexpected);
    CHECK(unexpected.ec == cbor::errc::incorrect_type);
    CHECK(unexpected.offset == 0);
    CHECK(untagged == point_with_no_tag{});
}

// Nesting: a tagged struct as a member, in a vector, as the value of a map and in an optional of a struct
// that has a tag of its own. An error inside a nested struct is reported at its place.
TEST_CASE("a tagged struct comes back from inside a struct, a vector, a map and an optional")
{
    const shape value{{1, -2}, {{3, 4}, {5, 6}}, {{"a", {7, 8}}, {"b", {9, 10}}}, their::point{11, 12}};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    shape back{};
    auto r = cbor::structs::decode(encoded, back);
    CHECK(r);
    CHECK(r.offset == encoded.size());
    CHECK(back == value);

    // No cut of the bytes reads outside of them: each one ends at the place of the cut, and the value is empty.
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        shape cut = value;
        auto failed = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        CHECK_FALSE(failed);
        CHECK(failed.ec == cbor::errc::unexpected_end);
        CHECK(failed.offset == kept);
        CHECK(cut == shape{});
    }

    std::vector<their::point> points{{1, 2}, {3, 4}};
    std::vector<std::byte> of_points, of_other_points;
    cbor::structs::encode(of_points, points);
    cbor::structs::encode(of_other_points, std::vector<point_with_another_tag>{{1, 2}, {3, 4}});
    auto wrong = cbor::structs::decode(of_other_points, points);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == cbor::errc::incorrect_type);
    // The head of the array is one byte, so the tag of the first element stands at the second byte.
    CHECK(wrong.offset == 1);
    CHECK(points.empty());
}

// A cbor::tagged_item is the tag and its content, for content that is no struct, and a tagged item may be
// the content of another one (RFC 8949, section 3.4).
TEST_CASE("a tagged item comes back, also around another tagged item, and refuses another tag number")
{
    std::vector<std::byte> encoded, plain;
    cbor::structs::encode(encoded, a_tagged_number{513});
    cbor::structs::encode(plain, std::uint16_t{513});
    // Tag 40000 has a head of three bytes.
    const std::size_t size_of_the_tag_head = 3;
    REQUIRE(encoded.size() == size_of_the_tag_head + plain.size());
    CHECK(std::ranges::equal(std::span{encoded}.subspan(size_of_the_tag_head), plain));
    a_tagged_number back{};
    auto r = cbor::structs::decode(encoded, back);
    CHECK(r);
    CHECK(back.content == 513);

    cbor::tagged_item<std::uint16_t, 40001> of_another_number{7};
    auto wrong = cbor::structs::decode(encoded, of_another_number);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == cbor::errc::incorrect_type);
    CHECK(wrong.offset == 0);
    CHECK(of_another_number.content == 0);

    std::uint16_t with_no_tag = 7;
    auto unexpected = cbor::structs::decode(encoded, with_no_tag);
    CHECK_FALSE(unexpected);
    CHECK(unexpected.ec == cbor::errc::incorrect_type);

    encoded.clear();
    cbor::structs::encode(encoded, a_tag_around_a_tag{{"inside"}});
    a_tag_around_a_tag nested{};
    auto both = cbor::structs::decode(encoded, nested);
    CHECK(both);
    CHECK(nested.content.content == "inside");
    cbor::tagged_item<std::string, 40001> one_tag_only{};
    auto inner_is_missing = cbor::structs::decode(encoded, one_tag_only);
    CHECK_FALSE(inner_is_missing);
    CHECK(inner_is_missing.ec == cbor::errc::incorrect_type);
    CHECK(inner_is_missing.offset == size_of_the_tag_head);
}

// A path names members and indices, and a tag is neither. So a path passes a tag on its way, and the read at
// its end checks the tag of the type that it fills.
TEST_CASE("a path reaches a member behind the tag of a struct")
{
    const shape value{{1, -2}, {{3, 4}, {5, 6}}, {{"a", {7, 8}}}, std::nullopt};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    std::int32_t y = 0;
    auto member = cbor::structs::at_path<"$.corners[1].y">(encoded, y);
    CHECK(member);
    CHECK(y == 6);
    their::point corner{};
    auto whole = cbor::structs::at_path<"$.corners[0]">(encoded, corner);
    CHECK(whole);
    CHECK(corner == their::point{3, 4});
    point_with_another_tag of_another_type{9, 9};
    auto wrong = cbor::structs::at_path<"$.origin">(encoded, of_another_type);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == cbor::errc::incorrect_type);
}

// The declaration of cbor::owning says that the bytes live as long as the value. A tagged struct with a view
// is such a value.
TEST_CASE("an owning value holds a tagged struct")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, shape{{1, -2}, {}, {}, std::nullopt});
    cbor::owning<shape> value;
    auto r = cbor::structs::decode(std::move(encoded), value);
    CHECK(r);
    CHECK(value->origin == their::point{1, -2});
}

namespace
{

// The declarations of encode and decode of cbor::structs say: decode reads what encode wrote, gives the place
// behind the item, and after an error the value holds T{}. The compiler runs the round trip and every cut of
// the bytes, so no cut reads outside of them.
template <class T> constexpr bool it_comes_back_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T decoded{};
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || decoded != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        T cut = value;
        auto failed = cbor::structs::decode(std::span<const std::byte>{encoded}.first(kept), cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || cut != T{})
            return false;
    }
    return true;
}

struct every_scalar {
    std::uint8_t a;
    std::uint16_t b;
    std::uint32_t c;
    std::uint64_t d;
    std::int8_t e;
    std::int16_t f;
    std::int32_t g;
    std::int64_t h;
    bool i;
    std::nullptr_t j;
    float k;
    double l;
    constexpr bool operator==(const every_scalar &) const = default;
};
struct texts_and_optionals {
    std::string copied;
    std::optional<std::string> full;
    std::optional<std::uint32_t> empty;
    std::vector<std::byte> bytes;
    constexpr bool operator==(const texts_and_optionals &) const = default;
};
struct views {
    std::string_view text;
    std::span<const std::byte> bytes;
    constexpr bool operator==(const views &other) const
    {
        return text == other.text && std::ranges::equal(bytes, other.bytes);
    }
};
struct inner_with_a_tag {
    std::int16_t x;
    cbor::tagged_item<cbor::tagged_item<std::string, 40000>, 40001> label;
    constexpr bool operator==(const inner_with_a_tag &) const = default;
};
struct outer_with_a_tag {
    inner_with_a_tag one;
    std::vector<inner_with_a_tag> many;
    std::optional<inner_with_a_tag> maybe;
    constexpr bool operator==(const outer_with_a_tag &) const = default;
};
struct holds_a_map_of_structs {
    std::map<std::string, inner_with_a_tag> named;
    std::vector<std::string> notes;
    bool operator==(const holds_a_map_of_structs &) const = default;
};

}
CBOR_DEFINE_TYPE(inner_with_a_tag, 1706);
CBOR_DEFINE_TYPE(outer_with_a_tag, 1707);
namespace
{

constexpr every_scalar the_bounds_of_every_scalar{
    std::numeric_limits<std::uint8_t>::max(), std::numeric_limits<std::uint16_t>::max(),
    std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint64_t>::max(),
    std::numeric_limits<std::int8_t>::min(), std::numeric_limits<std::int16_t>::min(),
    std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int64_t>::min(), true, nullptr, 1.5F, 1.1};
constexpr texts_and_optionals some_texts_and_optionals()
{
    return {"a text", std::string{"full"}, std::nullopt, {std::byte{1}, std::byte{255}}};
}
constexpr outer_with_a_tag some_tagged_structs()
{
    return {{-1, {{"a"}}}, {{2, {{"b"}}}, {3, {{""}}}}, inner_with_a_tag{4, {{"c"}}}};
}

// The least and the greatest value of each number type take the widest head of the type. clang ends a
// constant expression after a fixed count of steps, so g++ proves the three larger values and clang runs them
// in a test.
#if !defined(__clang__)
static_assert(it_comes_back_and_every_cut_fails(the_bounds_of_every_scalar));
static_assert(it_comes_back_and_every_cut_fails(some_texts_and_optionals()));
static_assert(it_comes_back_and_every_cut_fails(some_tagged_structs()));
static_assert(it_comes_back_and_every_cut_fails(every_scalar{}));
#endif
static_assert(it_comes_back_and_every_cut_fails(texts_and_optionals{}));
// The value is a named local: gcc 15 gives no constant expression for a temporary std::vector inside the
// static_assert.
static_assert([] {
    std::vector<inner_with_a_tag> value{{5, {{"d"}}}, {6, {{"e"}}}};
    return it_comes_back_and_every_cut_fails(value);
}());

// A view of a text and a view of bytes point into the bytes of the input, so the round trip compares what they
// point at; after a cut both are empty. A view of a text into bytes of the type std::byte is no constant
// expression, so this runs as a test.
bool views_come_back_and_every_cut_fails()
{
    const std::array<std::byte, 3> some_bytes{std::byte{1}, std::byte{2}, std::byte{3}};
    const views value{"a view", some_bytes};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    views decoded{};
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || !(decoded == value) || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        views cut = value;
        const std::span<const std::byte> the_cut_bytes = std::span<const std::byte>{encoded}.first(kept);
        auto failed = cbor::structs::decode(the_cut_bytes, cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || !cut.text.empty() ||
            !cut.bytes.empty())
            return false;
    }
    return true;
}

}

// A std::map is no constant expression before C++26, and the compiler has a limit of steps. So a struct with a
// map of tagged structs and the larger values run here, under the sanitizers.
TEST_CASE("a struct with a map of structs and larger values come back, and every cut of their bytes fails")
{
#if defined(__clang__)
    CHECK(it_comes_back_and_every_cut_fails(the_bounds_of_every_scalar));
    CHECK(it_comes_back_and_every_cut_fails(some_texts_and_optionals()));
    CHECK(it_comes_back_and_every_cut_fails(some_tagged_structs()));
    CHECK(it_comes_back_and_every_cut_fails(every_scalar{}));
#endif
    CHECK(it_comes_back_and_every_cut_fails(holds_a_map_of_structs{
        {{"first", {1, {{"one"}}}}, {"second", {-2, {{"two"}}}}}, {"a note", std::string(300, 'x'), ""}}));
    CHECK(it_comes_back_and_every_cut_fails(holds_a_map_of_structs{}));
    CHECK(views_come_back_and_every_cut_fails());
    // 300 structs give the array a head with two bytes of count. 70000 bytes give a text a head with four
    // bytes of length; that text is cut inside its head and near its end, not at each of its bytes.
    CHECK(it_comes_back_and_every_cut_fails(std::vector<inner_with_a_tag>(300, inner_with_a_tag{7, {{"many"}}})));
    const std::string long_text(70000, 'y');
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, long_text);
    std::string back;
    auto r = cbor::structs::decode(encoded, back);
    CHECK(r);
    CHECK(back == long_text);
    for (const std::size_t kept : {std::size_t{0}, std::size_t{1}, std::size_t{4}, std::size_t{5}, encoded.size() - 1}) {
        std::string cut = "kept";
        auto failed = cbor::structs::decode(std::span<const std::byte>{encoded}.first(kept), cut);
        CHECK_FALSE(failed);
        CHECK(failed.ec == cbor::errc::unexpected_end);
        CHECK(failed.offset == kept);
        CHECK(cut.empty());
    }
    // A map with integers as keys: a key in the head, a key of each width and a negative key.
    CHECK(it_comes_back_and_every_cut_fails(
        std::map<std::int64_t, std::string>{{-70000, "a"}, {-1, "b"}, {0, "c"}, {23, "d"}, {24, "e"}, {65536, "f"}}));
}

// A count comes from the peer. Each message here holds the head of 70000 items and then three of them: the
// head comes from the encode of a value with 70000 items. The read ends at the end of the bytes, and the value
// is empty.
TEST_CASE("a count that claims more items than the bytes hold is an unexpected end")
{
    const std::size_t count = 70000;
    // The head of an array or a map of 70000 items has five bytes; a text of one byte has two, a number one.
    const std::size_t size_of_the_head = 5;
    SUBCASE("in an array of texts")
    {
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, std::vector<std::string>(count, "a"));
        encoded.resize(size_of_the_head + 3 * 2);
        std::vector<std::string> value{"kept"};
        auto r = cbor::structs::decode(encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == encoded.size());
        CHECK(value.empty());
    }
    SUBCASE("in a map, read into a std::map and into a struct")
    {
        std::map<std::string, std::uint8_t> pairs;
        for (std::size_t i = 0; i < count; ++i)
            pairs.emplace(std::to_string(i), std::uint8_t{1});
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, pairs);
        // The first three keys in the order of the map are "0", "1" and "10": two texts of one byte, one of two.
        encoded.resize(size_of_the_head + 3 + 3 + 4);
        std::map<std::string, std::uint8_t> value{{"kept", 9}};
        auto r = cbor::structs::decode(encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == encoded.size());
        CHECK(value.empty());

        point_with_no_tag as_a_struct{9, 9};
        auto s = cbor::structs::decode(encoded, as_a_struct);
        CHECK_FALSE(s);
        CHECK(s.ec == cbor::errc::unexpected_end);
        CHECK(s.offset == encoded.size());
        CHECK(as_a_struct == point_with_no_tag{});
    }
}

namespace
{

// One item as the encode of cbor::structs writes it, appended to a message. A map is built here from its
// head and from keys and values that are encoded one by one, so that one map holds keys of many types.
template <class T> void append_the_item(std::vector<std::byte> &message, const T &item)
{
    cbor::structs::encode(message, item);
}

// The head of a map of `pairs` pairs, as the encode of a map of that many pairs starts. A map of up to 23
// pairs has a head of one byte (RFC 8949, section 3).
std::vector<std::byte> the_head_of_a_map_of(std::size_t pairs)
{
    std::map<std::string, std::uint8_t> of_that_size;
    for (std::size_t i = 0; i < pairs; ++i)
        of_that_size.emplace(std::to_string(i), std::uint8_t{0});
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, of_that_size);
    const std::size_t size_of_the_head = pairs < 24 ? 1 : 5;
    encoded.resize(size_of_the_head);
    return encoded;
}

// A map with a key of each type that is no text, and then the key "b". The values are numbers of one byte.
std::vector<std::byte> a_map_with_keys_of_every_type()
{
    std::vector<std::byte> message = the_head_of_a_map_of(9);
    const auto pair_with_the_key = [&](const auto &key) {
        append_the_item(message, key);
        append_the_item(message, std::uint8_t{1});
    };
    pair_with_the_key(std::uint64_t{70000});
    pair_with_the_key(std::int64_t{-5});
    pair_with_the_key(std::vector<std::byte>{std::byte{1}, std::byte{2}});
    pair_with_the_key(std::vector<std::string>{"a", "bc"});
    pair_with_the_key(std::vector<std::vector<std::string>>{{"a"}, {}, {"b", "c"}});
    pair_with_the_key(std::map<std::string, std::int32_t>{{"x", 1}, {"y", -2}});
    pair_with_the_key(cbor::tagged_item<std::string, 40000>{"tagged"});
    pair_with_the_key(true);
    append_the_item(message, std::string_view{"b"});
    append_the_item(message, std::string_view{"c"});
    return message;
}

}

// The declaration of the read of a struct says that a key that no member has is passed. A peer may send a key
// of any type. The read passes each of them and finds the member behind them; each cut of the bytes ends at
// the cut, inside a key of any type too.
TEST_CASE("a struct passes a key of every type that is no text, and every cut of such a map fails")
{
    const std::vector<std::byte> encoded = a_map_with_keys_of_every_type();
    b_is_a_text value{};
    auto r = cbor::structs::decode(encoded, value);
    REQUIRE(r);
    CHECK(r.offset == encoded.size());
    CHECK(value.b == "c");

    std::string_view by_path;
    auto found = cbor::structs::at_path<"$.b">(encoded, by_path);
    CHECK(found);
    CHECK(by_path == "c");

    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        const std::span<const std::byte> the_cut_bytes = std::span<const std::byte>{encoded}.first(kept);
        b_is_a_text cut{"kept"};
        auto failed = cbor::structs::decode(the_cut_bytes, cut);
        CHECK_FALSE(failed);
        CHECK(failed.ec == cbor::errc::unexpected_end);
        CHECK(failed.offset == kept);
        CHECK(cut.b.empty());
        std::string_view cut_by_path = "kept";
        auto not_found = cbor::structs::at_path<"$.b">(the_cut_bytes, cut_by_path);
        CHECK_FALSE(not_found);
        CHECK(not_found.ec == cbor::errc::unexpected_end);
        CHECK(cut_by_path.empty());
    }
}

// A key that is a map or an array states a count. This key claims 70000 pairs and 70000 elements, and the
// message ends behind its head: the pass ends at the end of the bytes.
TEST_CASE("a key that claims more items than the bytes hold is an unexpected end")
{
    for (const bool the_key_is_a_map : {true, false}) {
        std::vector<std::byte> encoded = the_head_of_a_map_of(1);
        if (the_key_is_a_map) {
            encoded.append_range(the_head_of_a_map_of(70000));
        } else {
            std::vector<std::byte> an_array;
            cbor::structs::encode(an_array, std::vector<std::string>(70000));
            // The head of an array of 70000 elements has five bytes.
            encoded.append_range(std::span{an_array}.first(5));
        }
        b_is_a_text value{"kept"};
        auto r = cbor::structs::decode(encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == encoded.size());
        CHECK(value.b.empty());
    }
}

// The declaration of encode into a span says that it gives output_too_small when the item does not fit. The
// destination here is a buffer of exactly each smaller size, so the sanitizer sees a write behind its end.
TEST_CASE("encode into a span of each size that is too small writes nothing behind it")
{
    const car value{"a car", {1600, "petrol", true}, "a note", {"red", "fast"}};
    std::vector<std::byte> whole;
    cbor::structs::encode(whole, value);
    for (std::size_t size = 0; size < whole.size(); ++size) {
        std::vector<std::byte> destination(size);
        auto refused = cbor::structs::encode(std::span{destination}, value);
        CHECK_FALSE(refused);
        CHECK(refused.ec == cbor::errc::output_too_small);
    }
    std::vector<std::byte> exact(whole.size());
    auto written = cbor::structs::encode(std::span{exact}, value);
    CHECK(written);
    CHECK(written.offset == whole.size());
    CHECK(exact == whole);
}

// The declaration of decode says that it reads the first item and gives the place behind it. Two items stand
// in one buffer here, with one more byte behind them, and the second read starts where the first ended.
TEST_CASE("decode reads the first item of several and says where it ends")
{
    const car first{"one", {1000, "petrol", false}, std::nullopt, {}};
    const car second{"two", {2000, "diesel", true}, "note", {"x"}};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, first);
    const std::size_t size_of_the_first = encoded.size();
    cbor::structs::encode(encoded, second);
    const std::size_t size_of_both = encoded.size();
    cbor::structs::encode(encoded, std::uint8_t{0});
    car value{};
    auto a = cbor::structs::decode(encoded, value);
    REQUIRE(a);
    CHECK(a.offset == size_of_the_first);
    CHECK(value == first);
    auto b = cbor::structs::decode(std::span<const std::byte>{encoded}.subspan(a.offset), value);
    REQUIRE(b);
    CHECK(a.offset + b.offset == size_of_both);
    CHECK(value == second);
}

