#include "edn.hpp"

#include <stdexcept>

using edn::bytes;
using edn::encoded;
using edn::is_refused;
using edn::is_written_as;

// Section 2.3.1: the escapes are those of JSON. A newline may stand in the string and a carriage return is
// lost there, so both get an escape. A character outside of ASCII stands for itself.
TEST_CASE("a text string has an escape where the notation needs one")
{
    is_written_as(encoded(std::string{"it's / a \x7f"}), "\"it's / a \x7f\"");
    is_written_as(encoded(std::string{"\"\\\b\f\n\r\t"}), R"("\"\\\b\f\n\r\t")");
    is_written_as(encoded(std::string{"D\u00f6mino \U0001F073\u2318\n!"}),
                  "\"D\u00f6mino \U0001F073\u2318\\n!\"");
    const int first_that_is_no_control_character = 0x20;
    for (int control = 0; control < first_that_is_no_control_character; ++control) {
        CAPTURE(control);
        std::string text;
        const auto r = cbor::diagnose(text, encoded(std::string(1, static_cast<char>(control))));
        CHECK(r);
        const bool is_an_escape_of_two = std::string_view{"\b\f\n\r\t"}.contains(static_cast<char>(control));
        CHECK(text.size() == (is_an_escape_of_two ? 4 : 8));
        if (!is_an_escape_of_two)
            CHECK(std::stoi(text.substr(3), nullptr, 16) == control);
    }
}

// The notation is UTF-8 itself (section 2.3.5), so a text with other bytes would make the whole output
// unreadable.
TEST_CASE("a text string that is not UTF-8 is refused at its head")
{
    for (const std::string wrong : {"\xff", "a\xc3", "\xed\xa0\x80", "\xc0\x80", "\x80"}) {
        is_refused(encoded(wrong), cbor::errc::invalid_utf8, 0);
        is_refused(encoded(std::vector<std::string>{"a", wrong}), cbor::errc::invalid_utf8, 3);
    }
}

TEST_CASE("a byte string is written in hexadecimal digits")
{
    is_written_as(encoded(bytes{std::byte{0}, std::byte{0x9a}, std::byte{0xff}}), "h'009aff'");
    is_written_as(encoded(std::vector<bytes>{{}, {std::byte{1}}}), "[h'', h'01']");
}

// The text grows while the bytes are read, so bytes inside of it would be read after their end.
TEST_CASE("diagnose refuses bytes that stand in its own text")
{
    std::string text(64, '\0');
    CHECK_THROWS_AS(std::ignore = cbor::diagnose(text, text), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::diagnose(text, std::span{text}.last(1)), std::invalid_argument);
    CHECK(text == std::string(64, '\0'));
}
