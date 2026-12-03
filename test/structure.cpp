#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstdint>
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
    auto whole = cbor::at_path<"$[1]">(row.encoded, inner);
    CHECK(whole);
    CHECK(inner.b == "c");

    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, car{"a car", {1600, "petrol", true}, std::nullopt, {"red", "fast"}});
    std::uint32_t cc = 0;
    auto member = cbor::at_path<"$.motor.cc">(encoded, cc);
    CHECK(member);
    CHECK(cc == 1600);
    engine motor{};
    auto nested = cbor::at_path<"$.motor">(encoded, motor);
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
template <> inline constexpr cbor::tag cbor::tag_of<their::point>{1703};

namespace
{

struct point_with_a_member_tag {
    static constexpr cbor::tag tag{1703};
    std::int32_t x;
    std::int32_t y;
    constexpr bool operator==(const point_with_a_member_tag &) const = default;
};
struct point_with_another_tag {
    static constexpr cbor::tag tag{1704};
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
    static constexpr cbor::tag tag{70000};
    their::point origin;
    std::vector<their::point> corners;
    std::map<std::string, their::point> named;
    std::optional<their::point> centre;
    constexpr bool operator==(const shape &) const = default;
};
using a_tagged_number = cbor::tagged_item<40000, std::uint16_t>;
using a_tag_around_a_tag = cbor::tagged_item<40001, cbor::tagged_item<40000, std::string>>;


}

// The declaration of cbor::tag says that a struct names its tag with a static member or from outside. Both
// give the same bytes, and the bytes are the tag and then the map that the same struct with no tag gives:
// the read of a cbor::tagged_item of that plain struct is not allowed, so the map is read as a std::map.
TEST_CASE("a struct that names a tag is written as the tag and then its map, in each way of naming")
{
    std::vector<std::byte> from_outside, by_member, plain;
    cbor::structs::encode(from_outside, their::point{3, -4});
    cbor::structs::encode(by_member, point_with_a_member_tag{3, -4});
    cbor::structs::encode(plain, point_with_no_tag{3, -4});
    CHECK(from_outside == by_member);

    cbor::tagged_item<1703, std::map<std::string, std::int32_t>> as_a_map{};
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

    cbor::tagged_item<40001, std::uint16_t> of_another_number{7};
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
    cbor::tagged_item<40001, std::string> one_tag_only{};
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
    auto member = cbor::at_path<"$.corners[1].y">(encoded, y);
    CHECK(member);
    CHECK(y == 6);
    their::point corner{};
    auto whole = cbor::at_path<"$.corners[0]">(encoded, corner);
    CHECK(whole);
    CHECK(corner == their::point{3, 4});
    point_with_another_tag of_another_type{9, 9};
    auto wrong = cbor::at_path<"$.origin">(encoded, of_another_type);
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
