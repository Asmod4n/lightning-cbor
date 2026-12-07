#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct checked {
    std::uint32_t id;
    std::u8string name;
    constexpr bool operator==(const checked &) const = default;
};
struct unchecked {
    std::uint32_t id;
    std::string name;
};

// One code point of each length that UTF-8 has: one, two, three and four bytes.

}
CBOR_DEFINE_TYPE_MEMBERS(checked, 2001);
CBOR_DEFINE_TYPE_MEMBERS(unchecked, 2001);
namespace
{

constexpr std::u8string_view text_of_every_length = u8"aé€\U0001F600";

// The classes of ill-formed UTF-8 of table 3-7 of the Unicode standard: a continuation byte with no lead
// byte, an overlong form, a surrogate, a code point above U+10FFFF and a sequence that the end of the text
// cuts.
constexpr std::array<std::string_view, 5> texts_that_are_not_utf8{"\x80", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80",
                                                                  "ab\xe2\x82"};

constexpr std::u8string with_the_bytes_of(std::string_view text)
{
    return std::u8string(std::from_range,
                         text | std::views::transform([](char from) { return static_cast<char8_t>(from); }));
}

// The compiler runs the check of simdutf too. A std::u8string comes back through cbor::structs and through
// both modes of cbor::schema, and a text that is not UTF-8 is refused by each of them.
constexpr bool a_text_of_utf8_comes_back_and_another_text_is_refused()
{
    checked value{7, std::u8string{text_of_every_length}};
    std::vector<std::byte> as_a_map, as_a_schema;
    cbor::structs::encode(as_a_map, value);
    cbor::schema::encode(as_a_schema, value);
    checked from_the_map{}, from_the_schema{}, trusted{};
    auto c = cbor::structs::decode(as_a_map, from_the_map);
    auto d = cbor::schema::decode(as_a_schema, from_the_schema);
    auto e = cbor::schema::unverified_decode(as_a_schema, trusted);
    if (!c || !d || !e || from_the_map != value || from_the_schema != value || trusted != value)
        return false;
    std::vector<std::byte> wrong;
    cbor::structs::encode(wrong, unchecked{7, "\xc0\xaf"});
    auto refused = cbor::structs::decode(wrong, from_the_map);
    return !refused && refused.ec == cbor::errc::invalid_utf8 && from_the_map == checked{};
}
// clang with libstdc++ does not build a std::u8string in a constant expression: the library declares a
// function of basic_string<char8_t> that clang then finds undefined. So g++ proves it, and clang runs the test.
#if !defined(__clang__)
static_assert(a_text_of_utf8_comes_back_and_another_text_is_refused());
#endif

}

// simdutf calls its path for the compiler experimental, so the same round trip runs as a test.
TEST_CASE("a std::u8string of UTF-8 comes back, and a text that is not UTF-8 is refused")
{
    CHECK(a_text_of_utf8_comes_back_and_another_text_is_refused());
}

// The declarations say that a std::u8string is checked at the read, and that the trusted mode of cbor::schema
// does not check it. The wrong text comes from the encode of a std::string, which the library does not check.
TEST_CASE("a read into a std::u8string refuses each class of text that is not UTF-8")
{
    for (const std::string_view wrong : texts_that_are_not_utf8) {
        CAPTURE(wrong.size());
        std::vector<std::byte> as_a_map, as_a_schema;
        cbor::structs::encode(as_a_map, unchecked{7, std::string{wrong}});
        cbor::schema::encode(as_a_schema, unchecked{7, std::string{wrong}});

        checked from_the_map{9, u8"kept"}, from_the_schema{9, u8"kept"}, trusted{9, u8"kept"};
        auto a = cbor::structs::decode(as_a_map, from_the_map);
        auto b = cbor::schema::decode(as_a_schema, from_the_schema);
        auto c = cbor::schema::unverified_decode(as_a_schema, trusted);
        CHECK_FALSE(a);
        CHECK_FALSE(b);
        CHECK(a.ec == cbor::errc::invalid_utf8);
        CHECK(b.ec == cbor::errc::invalid_utf8);
        // In cbor::schema the text stands after the tag of three bytes, the head of the struct, the id and the one entry of the table.
        CHECK(b.offset == 3 + 1 + 5 + 5);
        CHECK(from_the_map == checked{});
        CHECK(from_the_schema == checked{});
        // The trusted mode checks only the bounds, so it gives the bytes as they are.
        CHECK(c);
        CHECK(trusted == checked{7, with_the_bytes_of(wrong)});
        std::u8string trusted_by_path;
        auto f = cbor::schema::unverified_at_path<checked, "$.name">(as_a_schema, trusted_by_path);
        CHECK(f);
        CHECK(trusted_by_path == with_the_bytes_of(wrong));

        std::u8string by_path = u8"kept";
        auto d = cbor::at_path<"$.name">(as_a_map, by_path);
        auto e = cbor::schema::at_path<checked, "$.name">(as_a_schema, by_path);
        CHECK_FALSE(d);
        CHECK_FALSE(e);
        CHECK(d.ec == cbor::errc::invalid_utf8);
        CHECK(e.ec == cbor::errc::invalid_utf8);
        CHECK(by_path.empty());
    }
}

// The declarations say that a write of a std::u8string that is not UTF-8 throws std::invalid_argument, and
// that a std::vector then holds what it held before.
TEST_CASE("a write of a std::u8string throws for each class of text that is not UTF-8")
{
    for (const std::string_view wrong : texts_that_are_not_utf8) {
        CAPTURE(wrong.size());
        const checked value{7, with_the_bytes_of(wrong)};
        std::vector<std::byte> as_a_map{std::byte{1}}, as_a_schema{std::byte{1}};
        CHECK_THROWS_AS(cbor::structs::encode(as_a_map, value), std::invalid_argument);
        CHECK_THROWS_AS(cbor::schema::encode(as_a_schema, value), std::invalid_argument);
        CHECK(as_a_map.size() == 1);
        CHECK(as_a_schema.size() == 1);

        std::array<std::byte, 64> fixed{};
        CHECK_THROWS_AS(static_cast<void>(cbor::structs::encode(std::span{fixed}, value)), std::invalid_argument);
        CHECK_THROWS_AS(static_cast<void>(cbor::schema::encode(std::span{fixed}, value)), std::invalid_argument);
    }
}
