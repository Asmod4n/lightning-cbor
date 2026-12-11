// The requirement of a tag says whether an item stands behind its tag (RFC 8949, section 3.4), in the three forms
// that QCBOR names: a tag that must come, an optional tag, and no tag. COSE needs all three: COSE_Sign1 is sent
// with tag 18 or with no tag (RFC 9052, section 2), and the Sig_structure has no tag. Every expectation here is
// the bytes of the same item that cbor::tagged_item, a plain struct or a plain integer writes, so that the three
// forms never differ from what the RFC calls a tagged or an untagged item.
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace
{

struct point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const point &) const = default;
};
// The map of point with no description and no tag.
struct plain_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
};
// A class that lists its members and is a map with no tag.
class reading
{
  public:
    std::int32_t value = 0;
    reading() {}
    bool operator==(const reading &) const = default;
};
struct plain_reading {
    std::int32_t value = 0;
};
enum class colour : std::uint8_t { red = 1, green = 2, blue = 200 };

}
CBOR_DEFINE_TYPE(point, cbor::optional_tag{3701});
CBOR_DEFINE_TYPE_MEMBERS(reading, cbor::untagged, value);
CBOR_DEFINE_TYPE(colour, cbor::optional_tag{3702});
namespace
{

using code = cbor::tagged_item<std::string, cbor::optional_tag{3703}>;
using map_of_a_point = std::map<std::string, std::int32_t>;

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The compiler reads the bytes and every cut of them, so no read goes outside the bytes.
template <class T, class W> constexpr bool it_is_read_and_every_cut_fails(const W &written, const T &expected)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, written);
    T decoded{};
    auto read = cbor::structs::decode(bytes, decoded);
    if (!read || read.offset != bytes.size() || !(decoded == expected))
        return false;
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        T cut{};
        auto r = cbor::structs::decode(std::span{bytes}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

template <auto Tag>
concept takes_the_tag = requires { typename cbor::tagged_item<std::uint32_t, Tag>; };

// A tag of an item is a number of 0 or more that the user may take, or an optional tag of such a number. A
// cbor::tagged_item with no tag is the content alone, so cbor::untagged has no meaning there.
static_assert(takes_the_tag<3700> && takes_the_tag<std::uint64_t{3700}> && takes_the_tag<cbor::optional_tag{3700}>);
static_assert(!takes_the_tag<-3> && !takes_the_tag<true> && !takes_the_tag<cbor::untagged>);
static_assert(!takes_the_tag<1> && !takes_the_tag<cbor::optional_tag{1}>);
// One tag number gives one type, whatever the type of the integer that names it.
static_assert(std::same_as<cbor::tagged_item<std::string, 3600>, cbor::tagged_item<std::string, std::uint64_t{3600}>>);
static_assert(std::same_as<cbor::tagged_item<std::string, 3600>, cbor::tagged_item<std::string, std::int16_t{3600}>>);

static_assert(it_is_read_and_every_cut_fails(point{1, -2}, point{1, -2}));
static_assert(it_is_read_and_every_cut_fails(plain_point{1, -2}, point{1, -2}));
static_assert(it_is_read_and_every_cut_fails(colour::blue, colour::blue));
static_assert(it_is_read_and_every_cut_fails(std::uint8_t{200}, colour::blue));
static_assert(it_is_read_and_every_cut_fails(code{"a code"}, code{"a code"}));
static_assert(it_is_read_and_every_cut_fails(std::string{"a code"}, code{"a code"}));

TEST_CASE("an optional tag is written")
{
    CHECK(encoded(point{1, 2}) == encoded(cbor::tagged_item<map_of_a_point, 3701>{{{"x", 1}, {"y", 2}}}));
    CHECK(encoded(colour::blue) == encoded(cbor::tagged_item<std::uint8_t, 3702>{200}));
    CHECK(encoded(code{"a code"}) == encoded(cbor::tagged_item<std::string, 3703>{"a code"}));
}

TEST_CASE("an item with an optional tag is read with its tag and with no tag")
{
    point a_point{};
    CHECK(cbor::structs::decode(encoded(plain_point{3, 4}), a_point));
    CHECK(a_point == point{3, 4});
    CHECK(cbor::structs::decode(encoded(cbor::tagged_item<map_of_a_point, 3701>{{{"x", 5}, {"y", 6}}}), a_point));
    CHECK(a_point == point{5, 6});

    colour a_colour{};
    CHECK(cbor::structs::decode(encoded(std::uint8_t{2}), a_colour));
    CHECK(a_colour == colour::green);

    code a_code{};
    CHECK(cbor::structs::decode(encoded(std::string{"plain"}), a_code));
    CHECK(a_code.content == "plain");
}

TEST_CASE("an item with an optional tag is not read behind another tag")
{
    point a_point{};
    auto r = cbor::structs::decode(encoded(cbor::tagged_item<map_of_a_point, 3704>{{{"x", 5}, {"y", 6}}}), a_point);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);

    colour a_colour{};
    r = cbor::structs::decode(encoded(cbor::tagged_item<std::uint8_t, 3704>{2}), a_colour);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);

    code a_code{};
    r = cbor::structs::decode(encoded(cbor::tagged_item<std::string, 3704>{"x"}), a_code);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);
}

TEST_CASE("an item with no tag is written with no tag and is not read behind a tag")
{
    CHECK(encoded(reading{}) == encoded(plain_reading{}));
    reading read{};
    CHECK(cbor::structs::decode(encoded(plain_reading{7}), read));
    CHECK(read.value == 7);
    auto r = cbor::structs::decode(encoded(cbor::tagged_item<std::map<std::string, std::int32_t>, 3705>{{{"value", 7}}}),
                                   read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);
}

TEST_CASE("a std::variant selects an alternative with an optional tag by its tag and by the head of its content")
{
    using either = std::variant<std::string, point>;
    either read{};
    CHECK(cbor::structs::decode(encoded(plain_point{1, 2}), read));
    CHECK(read == either{point{1, 2}});
    read = std::string{};
    CHECK(cbor::structs::decode(encoded(point{3, 4}), read));
    CHECK(read == either{point{3, 4}});
    CHECK(cbor::structs::decode(encoded(std::string{"text"}), read));
    CHECK(read == either{std::string{"text"}});

    using code_or_number = std::variant<std::uint8_t, code>;
    code_or_number other{};
    CHECK(cbor::structs::decode(encoded(std::string{"plain"}), other));
    CHECK(std::get<code>(other).content == "plain");
    CHECK(cbor::structs::decode(encoded(code{"tagged"}), other));
    CHECK(std::get<code>(other).content == "tagged");
    CHECK(cbor::structs::decode(encoded(std::uint8_t{9}), other));
    CHECK(std::get<std::uint8_t>(other) == 9);
}

TEST_CASE("cbor::schema writes an optional tag and reads it as a tag that must come")
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, point{1, 2});
    point read{};
    CHECK(cbor::schema::decode(bytes, read));
    CHECK(read == point{1, 2});
}

}
