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
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// char8_t, char16_t and char32_t are each a text string of one character (RFC 8949, section 3.1, major type 3;
// UTF-8 by RFC 3629). The cases prove that for every value of each type, and for each place a data item stands.
namespace
{

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> out;
    cbor::structs::encode(out, value);
    return out;
}

template <class T> bool comes_back(const T &value)
{
    const std::vector<std::byte> out = encoded(value);
    T read{};
    const auto result = cbor::structs::decode(out, read);
    return result && result.offset == out.size() && read == value;
}

// The table of RFC 3629, section 3: the last character number of each count of octets, and the range that the
// definition of UTF-8 leaves out ("The definition of UTF-8 prohibits encoding character numbers between U+D800
// and U+DFFF").
constexpr char32_t last_of_one_octet = 0x7f;
constexpr char32_t last_of_two_octets = 0x7ff;
constexpr char32_t last_of_three_octets = 0xffff;
constexpr char32_t last_of_four_octets = 0x10ffff;
constexpr char32_t first_prohibited = 0xd800;
constexpr char32_t last_prohibited = 0xdfff;

constexpr std::size_t octets_by_the_table(char32_t number)
{
    return number <= last_of_one_octet ? 1 : number <= last_of_two_octets ? 2 : number <= last_of_three_octets ? 3 : 4;
}

constexpr bool is_a_character_by_the_table(char32_t number)
{
    return number <= last_of_four_octets && (number < first_prohibited || number > last_prohibited);
}

// One unit of the type holds a character of at most this many octets: a char8_t is one octet of UTF-8, a
// char16_t is one unit of UTF-16 and so a character below U+10000, a char32_t is any character.
template <class T>
constexpr std::size_t most_octets = std::same_as<T, char8_t> ? 1 : std::same_as<T, char16_t> ? 3 : 4;

constexpr std::size_t size_of_the_head_of_a_short_text = 1;

struct counts {
    std::uint32_t wrong_size = 0;
    std::uint32_t did_not_come_back = 0;
    std::uint32_t not_the_text_of_a_string = 0;
    std::uint32_t did_not_throw = 0;
};

// Every value from `first` to `last` of the type: a character comes back, its item has the size that the table
// of the RFC gives, and a std::string reads the same item as a text of that many bytes. Every other value throws.
template <class T> counts of_every_value(char32_t first, char32_t last)
{
    counts found;
    for (char32_t number = first;; ++number) {
        const T value = static_cast<T>(number);
        if (is_a_character_by_the_table(number) && octets_by_the_table(number) <= most_octets<T>) {
            const std::vector<std::byte> out = encoded(value);
            found.wrong_size += out.size() != size_of_the_head_of_a_short_text + octets_by_the_table(number);
            T read{};
            const auto result = cbor::structs::decode(out, read);
            found.did_not_come_back += !(result && result.offset == out.size() && read == value);
            std::string text;
            const auto as_a_text = cbor::structs::decode(out, text);
            found.not_the_text_of_a_string += !(as_a_text && text.size() == octets_by_the_table(number));
        } else {
            bool threw = false;
            try {
                encoded(value);
            } catch (const std::invalid_argument &) {
                threw = true;
            }
            found.did_not_throw += !threw;
        }
        if (number == last)
            break;
    }
    return found;
}

void every_count_is_zero(const counts &found)
{
    CHECK(found.wrong_size == 0);
    CHECK(found.did_not_come_back == 0);
    CHECK(found.not_the_text_of_a_string == 0);
    CHECK(found.did_not_throw == 0);
}

struct with_characters {
    char8_t narrow;
    char16_t wide;
    char32_t any;
    bool operator==(const with_characters &) const = default;
};

struct letter_of {
    char32_t letter;
};

}

TEST_CASE("every value of char8_t is a text of one character or throws")
{
    every_count_is_zero(of_every_value<char8_t>(0, static_cast<char32_t>(std::numeric_limits<char8_t>::max())));
}

TEST_CASE("every value of char16_t is a text of one character or throws")
{
    every_count_is_zero(of_every_value<char16_t>(0, static_cast<char32_t>(std::numeric_limits<char16_t>::max())));
}

// char32_t has more values than a test run can take. Every value up to the first range behind the last
// character is checked, and the last values of the type, which the same branch refuses.
TEST_CASE("every character of char32_t is a text of one character and every other value throws")
{
    constexpr char32_t a_range_behind_the_last_character = last_of_four_octets + 0x1000;
    every_count_is_zero(of_every_value<char32_t>(0, a_range_behind_the_last_character));
    every_count_is_zero(of_every_value<char32_t>(std::numeric_limits<char32_t>::max() - 0x1000,
                                                 std::numeric_limits<char32_t>::max()));
}

// The bytes of a character are the bytes of the text that holds that character alone: the library writes the
// same item for both. The characters are the first and the last of each row of the table of RFC 3629.
TEST_CASE("a character is written as the text of that character")
{
    CHECK(encoded(U'\u007f') == encoded(std::u8string{u8"\u007f"}));
    CHECK(encoded(U'\u0080') == encoded(std::u8string{u8"\u0080"}));
    CHECK(encoded(U'߿') == encoded(std::u8string{u8"߿"}));
    CHECK(encoded(U'ࠀ') == encoded(std::u8string{u8"ࠀ"}));
    CHECK(encoded(U'￿') == encoded(std::u8string{u8"￿"}));
    CHECK(encoded(U'\U00010000') == encoded(std::u8string{u8"\U00010000"}));
    CHECK(encoded(U'\U0010ffff') == encoded(std::u8string{u8"\U0010ffff"}));
    CHECK(encoded(u'€') == encoded(std::u8string{u8"€"}));
    CHECK(encoded(u8'a') == encoded(std::u8string{u8"a"}));
}

TEST_CASE("a character stands where a data item stands")
{
    CHECK(comes_back(with_characters{u8'a', u'€', U'\U0001F600'}));
    CHECK(comes_back(std::vector<char32_t>{U'a', U'é', U'\U0001F600'}));
    CHECK(comes_back(std::vector<char8_t>{u8'a', u8'b'}));
    CHECK(comes_back(std::array<char16_t, 2>{u'a', u'€'}));
    CHECK(comes_back(std::tuple<char8_t, char32_t>{u8'a', U'é'}));
    CHECK(comes_back(std::optional<char32_t>{U'é'}));
    CHECK(comes_back(std::optional<char32_t>{}));
    CHECK(comes_back(std::map<std::string, char32_t>{{"first", U'a'}, {"second", U'é'}}));
    CHECK(comes_back(std::map<char32_t, std::uint8_t>{{U'a', 1}, {U'é', 2}}));
}

// A std::vector<char8_t> is an array of texts, not one text: three items of two bytes each behind the head
// of the array.
TEST_CASE("a vector of characters is an array of texts of one character")
{
    const std::vector<std::byte> out = encoded(std::vector<char8_t>{u8'a', u8'b', u8'c'});
    std::vector<std::string> texts;
    const auto result = cbor::structs::decode(out, texts);
    CHECK(result.ec == cbor::errc{});
    CHECK(texts == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("at_path reads a character")
{
    const std::vector<std::byte> out = encoded(letter_of{U'é'});
    char32_t letter{};
    const auto result = cbor::structs::at_path<"$.letter">(out, letter);
    CHECK(result.ec == cbor::errc{});
    CHECK(letter == U'é');
}

TEST_CASE("an item that is no single character of the type gives its error code")
{
    char8_t narrow{};
    char16_t wide{};
    char32_t any{};
    // Another major type.
    CHECK(cbor::structs::decode(encoded(std::uint8_t{7}), any).ec == cbor::errc::incorrect_type);
    CHECK(cbor::structs::decode(encoded(std::vector<std::byte>{std::byte{}}), any).ec == cbor::errc::incorrect_type);
    // No character, more than one, and more bytes than a character has.
    CHECK(cbor::structs::decode(encoded(std::string{}), any).ec == cbor::errc::result_out_of_range);
    CHECK(cbor::structs::decode(encoded(std::string{"ab"}), any).ec == cbor::errc::result_out_of_range);
    CHECK(cbor::structs::decode(encoded(std::string{"abcde"}), any).ec == cbor::errc::result_out_of_range);
    // A character that one unit of the type does not hold.
    CHECK(cbor::structs::decode(encoded(U'é'), narrow).ec == cbor::errc::result_out_of_range);
    CHECK(cbor::structs::decode(encoded(U'\U0001F600'), wide).ec == cbor::errc::result_out_of_range);
    // The bytes end inside the text.
    const std::vector<std::byte> whole = encoded(U'€');
    CHECK(cbor::structs::decode(std::span{whole}.first(whole.size() - 1), any).ec == cbor::errc::unexpected_end);
}

// PROVISIONAL (question to the owner, 2026-12-07): a text that is not UTF-8 has no form that an encoder of the
// library writes from valid values, so these inputs are a std::string with escapes, as test/utf8.cpp makes them:
// an overlong form, a surrogate, a tail octet with no first octet and a sequence that the text cuts.
TEST_CASE("a text that is not UTF-8 gives invalid_utf8")
{
    char32_t any{};
    for (const std::string_view text : {"\xc0\xaf", "\xed\xa0\x80", "\x80", "\xe2\x82", "a\x80"})
        CHECK(cbor::structs::decode(encoded(std::string{text}), any).ec == cbor::errc::invalid_utf8);
}

// RFC 3629, section 4: each octet after the first octet of a character is a tail octet. A text of two octets
// whose second octet is an ASCII character is no character. The input is the text "é" with its last octet
// changed to the octet of the text "a".
TEST_CASE("a first octet before an octet that is no tail octet gives invalid_utf8")
{
    std::vector<std::byte> text = encoded(std::string{"é"});
    text.back() = encoded(std::string{"a"}).back();
    char32_t any{};
    const auto r = cbor::structs::decode(text, any);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::invalid_utf8);
}
