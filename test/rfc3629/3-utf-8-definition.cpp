// Texts, byte strings and characters. A row is a value and its bytes, or an item and the error of the type
// that cannot hold it.
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;

} // namespace

namespace
{

// RFC 3629, section 3: the last character of each count of octets, and the characters that UTF-8 prohibits.
constexpr std::size_t octets_of(char32_t character)
{
    return character <= 0x7f ? 1 : character <= 0x7ff ? 2 : character <= 0xffff ? 3 : 4;
}
constexpr bool is_a_character(char32_t character)
{
    return character <= 0x10ffff && (character < 0xd800 || character > 0xdfff);
}

// Every value of the type from `first` to `last` is a text of one character that comes back, or its encode
// throws.
template <class T> std::size_t wrong_values(char32_t first, char32_t last, std::size_t most_octets)
{
    std::size_t wrong = 0;
    for (char32_t character = first; character <= last && character >= first; ++character) {
        const T value = static_cast<T>(character);
        bytes item;
        try {
            cbor::structs::encode(item, value);
        } catch (const std::invalid_argument &) {
            wrong += is_a_character(character) && octets_of(character) <= most_octets;
            continue;
        }
        T read{};
        const auto r = cbor::structs::decode(item, read);
        wrong += !r || read != value || !is_a_character(character) || item.size() != 1 + octets_of(character);
    }
    return wrong;
}

} // namespace

TEST_CASE("each value of a character type is a text of one character, or no character")
{
    CHECK(wrong_values<char8_t>(0, 0xff, 1) == 0);
    CHECK(wrong_values<char16_t>(0, 0xffff, 3) == 0);
    CHECK(wrong_values<char32_t>(0, 0x110fff, 4) == 0);
    CHECK(wrong_values<char32_t>(0xfffff000, 0xffffffff, 4) == 0);
    CHECK(every_way_of_structs(u8'a') == encoded(std::string{"a"}));
    CHECK(every_way_of_structs(u'€') == encoded(std::string{"€"}));
    CHECK(every_way_of_structs(U'\U0010ffff') == encoded(std::string{"\U0010ffff"}));
    // A list of characters is a list of texts.
    CHECK(every_way_of_structs(std::vector<char8_t>{u8'a', u8'b'}) ==
          encoded(std::vector<std::string>{"a", "b"}));
    every_way_of_structs(std::map<char32_t, std::optional<char32_t>>{{U'a', U'é'}, {U'é', std::nullopt}});

    for (const std::string text : {"", "ab", "abcde"})
        structs_refuse<char32_t>(encoded(text), errc::result_out_of_range, 0, U'x');
    structs_refuse<char8_t>(encoded(U'é'), errc::result_out_of_range, 0, u8'x');
    structs_refuse<char16_t>(encoded(U'\U0001F600'), errc::result_out_of_range, 0, u'x');
}

// The classes of ill-formed UTF-8 of table 3-7 of the Unicode standard: an octet with no first octet, an
// overlong form, a surrogate, a character above U+10FFFF, a sequence that ends too soon and one with an ASCII
// octet inside.
TEST_CASE("a text that is not UTF-8 is refused at its head")
{
    const std::string wrong_texts[]{
        "\x80", "\xc0\xaf", "\xe0\x80\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82", "\xc3\x61"};
    for (const std::string &wrong : wrong_texts) {
        CAPTURE(wrong.size());
        structs_refuse<char32_t>(encoded(wrong), errc::invalid_utf8, 0, U'x');
#if defined(CBOR_CHECKS_UTF8)
        std::u8string value;
        for (const char octet : wrong)
            value.push_back(static_cast<char8_t>(octet));
        structs_refuse<std::u8string>(encoded(wrong), errc::invalid_utf8, 0, u8"before");
        const bytes message = schema_message(wrong);
        schema_refuses<std::u8string>(message, errc::invalid_utf8, ways::place_in_the_struct<std::u8string>);
        // The unverified read gives the octets as they are.
        std::u8string read;
        CHECK(cbor::schema::unverified_at_path<"$.item", decltype(ways::in_a_struct(value))>(message, read));
        CHECK(read == value);

        bytes destination = encoded(std::uint8_t{1});
        std::array<std::byte, 64> fixed{};
        CHECK_THROWS_AS(cbor::structs::encode(destination, value), std::invalid_argument);
        CHECK_THROWS_AS(cbor::schema::encode(destination, ways::in_a_struct(value)), std::invalid_argument);
        CHECK(destination == encoded(std::uint8_t{1}));
        CHECK_THROWS_AS(std::ignore = cbor::structs::encode(fixed, value), std::invalid_argument);
        CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, ways::in_a_struct(value)),
                        std::invalid_argument);
#endif
    }
#if defined(CBOR_CHECKS_UTF8)
    CHECK(every_way_but_replace(std::u8string{u8"aé€\U0001F600"}) == encoded(std::string{"aé€\U0001F600"}));
#endif
}
