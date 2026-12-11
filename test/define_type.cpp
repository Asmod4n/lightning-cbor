// CBOR_DEFINE_TYPE gives a tag to a type from outside the type. A tagged data item is the tag number and then its
// content (RFC 8949, section 3.4), so every expectation here is the bytes of a cbor::tagged_item with the same
// number and content: the two forms must not differ on the wire. Before this macro, a description of an
// enumeration was dropped with no error, and the tag never reached the wire.
#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace
{

enum class colour : std::uint8_t { red = 1, green = 2, blue = 200 };
enum class level : std::int16_t { low = -5, high = 300 };
enum class plain : std::uint8_t { one = 1 };

struct point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const point &) const = default;
};

struct canvas {
    colour fill = colour::red;
    std::vector<colour> palette;
    std::optional<colour> border;
    bool operator==(const canvas &) const = default;
};

// The same map as canvas, with each enumeration written as a cbor::tagged_item.
struct canvas_on_the_wire {
    cbor::tagged_item<std::uint8_t, 3501> fill;
    std::vector<cbor::tagged_item<std::uint8_t, 3501>> palette;
    std::optional<cbor::tagged_item<std::uint8_t, 3501>> border;
};

}
CBOR_DEFINE_TYPE(colour, 3501);
CBOR_DEFINE_TYPE(level, 70000);
CBOR_DEFINE_TYPE(point, 3502);
CBOR_DEFINE_TYPE(canvas, 3503);
CBOR_DEFINE_TYPE(canvas_on_the_wire, 3503);
namespace
{

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The compiler runs the round trip and every cut, so no read goes outside the bytes.
template <class T> constexpr bool it_comes_back_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    T decoded{};
    auto read = cbor::structs::decode(bytes, decoded);
    if (!read || read.offset != bytes.size() || !(decoded == value))
        return false;
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        T cut{};
        auto r = cbor::structs::decode(std::span{bytes}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

static_assert(it_comes_back_and_every_cut_fails(colour::blue));
static_assert(it_comes_back_and_every_cut_fails(level::low));
static_assert(it_comes_back_and_every_cut_fails(point{-1, 2}));

TEST_CASE("an enumeration with a tag is the tag and then the integer of its underlying type")
{
    CHECK(encoded(colour::blue) == encoded(cbor::tagged_item<std::uint8_t, 3501>{200}));
    CHECK(encoded(level::low) == encoded(cbor::tagged_item<std::int16_t, 70000>{-5}));
    CHECK(encoded(level::high) == encoded(cbor::tagged_item<std::int16_t, 70000>{300}));
    // An enumeration with no description keeps the plain integer.
    CHECK(encoded(plain::one) == encoded(std::uint8_t{1}));
}

TEST_CASE("an enumeration with a tag is read only behind its own tag")
{
    colour read{};
    auto r = cbor::structs::decode(encoded(cbor::tagged_item<std::uint8_t, 3501>{2}), read);
    CHECK(r);
    CHECK(read == colour::green);

    r = cbor::structs::decode(encoded(std::uint8_t{2}), read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);

    r = cbor::structs::decode(encoded(cbor::tagged_item<std::uint8_t, 3504>{2}), read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);

    // The tag is right and the content is a text: the error stands at the content, behind the tag head.
    const std::vector<std::byte> text = encoded(std::string{"red"});
    const std::vector<std::byte> tagged_text = encoded(cbor::tagged_item<std::string, 3501>{"red"});
    r = cbor::structs::decode(tagged_text, read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == tagged_text.size() - text.size());

    // A number outside the underlying type.
    r = cbor::structs::decode(encoded(cbor::tagged_item<std::uint16_t, 3501>{256}), read);
    CHECK(!r);
}

TEST_CASE("an aggregate with CBOR_DEFINE_TYPE is its tag and then the map of its members")
{
    CHECK(encoded(point{1, 2}) ==
          encoded(cbor::tagged_item<std::map<std::string, std::int32_t>, 3502>{{{"x", 1}, {"y", 2}}}));
}

TEST_CASE("a struct holds an enumeration with a tag as a member, an element and an optional")
{
    const canvas value{colour::blue, {colour::red, colour::green}, colour::green};
    const canvas_on_the_wire same{{200}, {{1}, {2}}, cbor::tagged_item<std::uint8_t, 3501>{2}};
    CHECK(encoded(value) == encoded(same));
    canvas read{};
    CHECK(cbor::structs::decode(encoded(same), read));
    CHECK(read == value);

    const canvas with_no_border{colour::red, {}, std::nullopt};
    CHECK(it_comes_back_and_every_cut_fails(with_no_border));
    CHECK(it_comes_back_and_every_cut_fails(value));
}

TEST_CASE("a std::variant selects an enumeration with a tag by its tag")
{
    using either = std::variant<std::uint8_t, colour>;
    either read{};
    CHECK(cbor::structs::decode(encoded(colour::blue), read));
    CHECK(read == either{colour::blue});
    CHECK(cbor::structs::decode(encoded(std::uint8_t{200}), read));
    CHECK(read == either{std::uint8_t{200}});

    either wrong{};
    auto r = cbor::structs::decode(encoded(cbor::tagged_item<std::string, 3501>{"red"}), wrong);
    CHECK(!r);
}

TEST_CASE("cbor::structs::at_path reads an enumeration with a tag")
{
    const std::vector<std::byte> bytes = encoded(canvas{colour::blue, {colour::red, colour::green}, std::nullopt});
    colour fill{};
    CHECK(cbor::structs::at_path<"$.fill">(bytes, fill));
    CHECK(fill == colour::blue);
    colour second{};
    CHECK(cbor::structs::at_path<"$.palette[1]">(bytes, second));
    CHECK(second == colour::green);
}

}
