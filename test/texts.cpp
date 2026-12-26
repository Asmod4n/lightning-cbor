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

// The compiler runs every way on the two sides of the first head with a byte behind it.
static_assert(holds_at_compile_time(std::string{"twenty-three characters"}));
static_assert(holds_at_compile_time(std::string{"twenty-four characters.."}));
static_assert(holds_at_compile_time(bytes{std::byte{1}, std::byte{255}}));
static_assert(holds_at_compile_time(std::array<std::byte, 24>{std::byte{1}}));

constexpr std::string_view a_long_text = "a text that is longer than a small string holds";

template <std::size_t N> void a_byte_string_of(std::size_t size_of_the_head)
{
    std::array<std::byte, N> fixed{};
    std::ranges::generate(fixed, [next = 0]() mutable { return static_cast<std::byte>(++next); });
    const bytes grown(fixed.begin(), fixed.end());
    const bytes item = every_way_of_structs(fixed);
    CHECK(item.size() == size_of_the_head + N);
    // clang does not compile a struct of cbor::schema that holds a std::array of 16 kB or more.
    if constexpr (N <= 256)
        every_way(fixed);
    CHECK(every_way_but_replace(grown, {std::byte{7}}) == item);
    CHECK(every_way_but_replace(std::span<const std::byte>{grown}) == item);
    const std::string text(N, 'x');
    CHECK(every_way_but_replace(text, "before").size() == item.size());
    CHECK(every_way_but_replace(std::string_view{text}) == encoded(text));
    // A small item stands on each side of the long one, so the encoder must keep their order.
    CHECK(encoded(std::tuple<std::uint8_t, std::string, std::uint8_t>{1, text, 3}) ==
          ways::between_two_numbers(encoded(text)));
}

} // namespace

// RFC 8949, section 3: the length takes 0, 1, 2 or 4 bytes behind the initial byte.
TEST_CASE("a text and a byte string of each size of the head")
{
    a_byte_string_of<0>(1);
    a_byte_string_of<1>(1);
    a_byte_string_of<23>(1);
    a_byte_string_of<24>(2);
    a_byte_string_of<255>(2);
    a_byte_string_of<256>(3);
    a_byte_string_of<65535>(3);
    a_byte_string_of<65536>(5);
}

TEST_CASE("a text and a byte string that the type does not take")
{
    const std::array<std::byte, 4> four{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    const std::array<std::byte, 5> five{};
    using fixed = std::array<std::byte, 4>;
    // The type states the count, so another count is another type.
    structs_refuse<fixed>(encoded(five), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::array<std::byte, 3>{}), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::string{"abcd"}), errc::incorrect_type, 0, four);
    // A length that claims more bytes than the input holds.
    structs_refuse<std::string>(ways::the_first(150, encoded(std::string(300, 'x'))), errc::unexpected_end,
                                150, "before");

    const std::size_t place = ways::place_in_the_struct<std::string>;
    schema_refuses<std::string>(schema_message(bytes(2)), errc::incorrect_type, place);
    schema_refuses<bytes>(schema_message(std::string{"ab"}), errc::incorrect_type, place);
    schema_refuses<fixed>(schema_message(five), errc::incorrect_type, ways::place_in_the_struct<fixed>);

    // The head of cbor::schema is longer than it must be, and each decoder takes it.
    structs_read(ways::schema_item(std::string{"text"}), std::string{"text"});
    structs_read(ways::schema_item(bytes(3)), bytes(3));
}

namespace
{

template <class B> void bytes_of_this_type_are_taken()
{
    struct record {
        std::string text;
        bool operator==(const record &) const = default;
    };
    std::vector<B> item;
    cbor::structs::encode(item, a_long_text);
    std::string_view view;
    std::string copy;
    REQUIRE(cbor::structs::decode(item, view));
    REQUIRE(cbor::structs::decode(item, copy));
    CHECK(view == a_long_text);
    CHECK(copy == a_long_text);
    // A view points into the input, and a copy does not.
    CHECK(static_cast<const void *>(view.data()) ==
          static_cast<const void *>(&*(item.end() - std::ssize(view))));
    CHECK(static_cast<const void *>(copy.data()) != static_cast<const void *>(view.data()));

    std::vector<B> message;
    cbor::schema::encode(message, ways::in_a_struct(copy));
    using root = decltype(ways::in_a_struct(copy));
    using root_of_a_view = decltype(ways::in_a_struct(view));
    const std::span<const B> as_a_span{message};
    const void *const place_of_the_text =
        &message[ways::place_in_the_struct<std::string> + 1 + sizeof(std::uint32_t)];
    const auto is_in_the_message = [&](const cbor::decode_result &r, std::string_view text) {
        CHECK(r);
        CHECK(text == a_long_text);
        CHECK(static_cast<const void *>(text.data()) == place_of_the_text);
    };
    root_of_a_view read{};
    is_in_the_message(cbor::schema::decode(message, read), read.item);
    is_in_the_message(cbor::schema::decode(as_a_span, read), read.item);
    is_in_the_message(cbor::schema::unverified_decode(message, read), read.item);
    is_in_the_message(cbor::schema::unverified_decode(as_a_span, read), read.item);
    is_in_the_message(cbor::schema::at_path<"$.item", root>(message, view), view);
    is_in_the_message(cbor::schema::at_path<"$.item", root>(as_a_span, view), view);
    is_in_the_message(cbor::schema::unverified_at_path<"$.item", root>(message, view), view);
    is_in_the_message(cbor::schema::unverified_at_path<"$.item", root>(as_a_span, view), view);
}

} // namespace

TEST_CASE("the input and the output are bytes of each type, and a view points into the input")
{
    bytes_of_this_type_are_taken<std::byte>();
    bytes_of_this_type_are_taken<unsigned char>();
    bytes_of_this_type_are_taken<char>();
}

// The declaration of cbor::owning says that it keeps the bytes that its views point into.
TEST_CASE("an owning keeps the bytes of its view, also after a move")
{
    using owning_text = cbor::owning<std::string_view, bytes>;
    owning_text first;
    REQUIRE(cbor::structs::decode(encoded(a_long_text), first));
    owning_text second = std::move(first);
    CHECK(*second == a_long_text);
    CHECK(first->empty());
    const std::string another = "another text that is longer than a small string holds";
    REQUIRE(cbor::structs::decode(encoded(another), first));
    second = std::move(first);
    CHECK(*second == another);
    CHECK(first->empty());
    bytes cut = encoded(another);
    cut.pop_back();
    CHECK(cbor::structs::decode(std::move(cut), second).ec == errc::unexpected_end);
    CHECK(second->empty());
}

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
#if defined(WITH_UTF8CHECKS)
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
#if defined(WITH_UTF8CHECKS)
    CHECK(every_way_but_replace(std::u8string{u8"aé€\U0001F600"}) == encoded(std::string{"aé€\U0001F600"}));
#endif
}
