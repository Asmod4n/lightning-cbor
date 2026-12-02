#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <span>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{

// The compiler runs a round trip of a text through a copy and through a view, and every cut of the bytes. A
// read outside the bytes is not a constant expression, so each static_assert is a proof for its input.
constexpr bool a_text_comes_back_and_every_cut_fails(std::string_view text)
{
    std::vector<char> encoded;
    cbor::structs::encode(encoded, text);
    std::string copied;
    auto copy = cbor::structs::decode(encoded, copied);
    std::string_view viewed;
    auto view = cbor::structs::decode(encoded, viewed);
    if (!copy || !view || copied != text || viewed != text || view.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::string_view cut = text;
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end || r.offset != kept || !cut.empty())
            return false;
    }
    return true;
}

static_assert(a_text_comes_back_and_every_cut_fails(""));
static_assert(a_text_comes_back_and_every_cut_fails("a"));
// 23 and 24 bytes stand on the two sides of the first head with a following byte.
static_assert(a_text_comes_back_and_every_cut_fails("twenty-three characters"));
static_assert(a_text_comes_back_and_every_cut_fails("twenty-four characters.."));

// The diagnostic notation of a text with no escape is the text in quotes. A row with a backslash needs an
// unescape, which a test would have to write itself, so those rows are left to the interop check.
bool is_a_text_with_no_escape(const example &row, std::string &text)
{
    const std::string &d = row.diagnostic;
    if (d.size() < 2 || d.front() != '"' || d.back() != '"' || d.find('\\') != std::string::npos)
        return false;
    text = d.substr(1, d.size() - 2);
    return true;
}

// h'0102' is the diagnostic notation of a byte string.
bool is_a_byte_string(const example &row, std::vector<std::byte> &bytes)
{
    const std::string &d = row.diagnostic;
    if (!d.starts_with("h'") || d.back() != '\'')
        return false;
    const std::size_t digits_of_a_byte = 2;
    const int base_of_hex = 16;
    for (std::size_t at = digits_of_a_byte; at + digits_of_a_byte < d.size(); at += digits_of_a_byte) {
        unsigned value = 0;
        const std::string_view digits = std::string_view{d}.substr(at, digits_of_a_byte);
        std::from_chars(std::to_address(digits.begin()), std::to_address(digits.end()), value, base_of_hex);
        bytes.push_back(static_cast<std::byte>(value));
    }
    return true;
}

}

// RFC 8949 Appendix A is the official list of examples. A text must come out as a copy and as a view.
TEST_CASE("decode reads each text string of RFC 8949 Appendix A that has no escape")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        std::string expected;
        if (!is_a_text_with_no_escape(row, expected))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        std::string copied = "set before the call";
        auto copy = cbor::structs::decode(row.encoded, copied);
        CHECK(copy);
        CHECK(copied == expected);
        std::string_view viewed;
        auto view = cbor::structs::decode(row.encoded, viewed);
        CHECK(view);
        CHECK(viewed == expected);
        CHECK(view.offset == row.encoded.size());

        std::vector<std::byte> written;
        cbor::structs::encode(written, expected);
        CHECK(written == row.encoded);
    }
    // "", "a" and "IETF". A parser of the table that finds fewer would let this test pass with nothing checked.
    CHECK(rows == 3);
}

TEST_CASE("decode reads each byte string of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        std::vector<std::byte> expected;
        if (!is_a_byte_string(row, expected))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        std::vector<std::byte> copied;
        auto copy = cbor::structs::decode(row.encoded, copied);
        CHECK(copy);
        CHECK(copied == expected);
        std::span<const std::byte> viewed;
        auto view = cbor::structs::decode(row.encoded, viewed);
        CHECK(view);
        CHECK(std::ranges::equal(viewed, expected));

        std::vector<std::byte> written;
        cbor::structs::encode(written, expected);
        CHECK(written == row.encoded);
    }
    // h'' and h'01020304'.
    CHECK(rows == 2);
}

// The declaration says that the type decides: a view points into the input, a copy does not.
TEST_CASE("a view points into the input and a copy does not")
{
    std::vector<char> encoded;
    cbor::structs::encode(encoded, std::string_view{"a text that is longer than a small string holds"});
    std::string_view viewed;
    auto view = cbor::structs::decode(encoded, viewed);
    REQUIRE(view);
    CHECK(viewed.data() >= encoded.data());
    CHECK(std::to_address(viewed.end()) == std::to_address(encoded.end()));
    std::string copied;
    auto copy = cbor::structs::decode(encoded, copied);
    REQUIRE(copy);
    CHECK(copied == viewed);
    CHECK(copied.data() != viewed.data());
}

// An owning keeps the bytes, so its view must stay right after the buffer of the caller is gone and after
// the owning itself moved.
TEST_CASE("an owning keeps the bytes that its view points into")
{
    const std::string_view text = "a text that is longer than a small string holds";
    cbor::owning<std::string_view, std::vector<char>> first;
    {
        std::vector<char> encoded;
        cbor::structs::encode(encoded, text);
        auto r = cbor::structs::decode(std::move(encoded), first);
        REQUIRE(r);
    }
    CHECK(*first == text);
    cbor::owning<std::string_view, std::vector<char>> second = std::move(first);
    CHECK(*second == text);
    CHECK(first->empty());

    SUBCASE("after an error the value is empty")
    {
        std::vector<char> cut;
        cbor::structs::encode(cut, text);
        cut.pop_back();
        auto r = cbor::structs::decode(std::move(cut), second);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(second->empty());
    }
}

// A length that is greater than the bytes left must be an error and not a read past the end.
TEST_CASE("a string that claims more bytes than the input holds is an unexpected end")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::string(300, 'x'));
    encoded.resize(encoded.size() / 2);
    std::string value = "set before the call";
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::unexpected_end);
    CHECK(r.offset == encoded.size());
    CHECK(value.empty());
}
