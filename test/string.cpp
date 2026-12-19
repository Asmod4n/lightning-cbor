#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <list>
#include <span>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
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
    // A move assignment to an owning that holds a value takes the bytes and the view as the move constructor
    // does.
    const std::string_view other = "another text that is longer than a small string holds";
    {
        std::vector<char> encoded;
        cbor::structs::encode(encoded, other);
        REQUIRE(cbor::structs::decode(std::move(encoded), first));
    }
    second = std::move(first);
    CHECK(*second == other);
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

namespace
{

template <std::size_t N> constexpr std::array<std::byte, N> bytes_that_count_up()
{
    std::array<std::byte, N> made{};
    for (std::size_t i = 0; i < N; ++i)
        made.at(i) = static_cast<std::byte>(i);
    return made;
}

// A std::array<std::byte, N> is a byte string with no tag (owner, 2026-12-08). Its head is the one of RFC 8949,
// section 3.1, with the count N: the count stands in the initial byte below 24, and in 1, 2 or 4 more bytes
// above it. `head` is that head, written from the RFC. Every cut of the bytes must be an unexpected end at the
// place of the cut.
template <std::size_t N>
constexpr bool a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails(std::initializer_list<std::uint8_t> head)
{
    const std::array<std::byte, N> value = bytes_that_count_up<N>();
    std::vector<std::byte> expected;
    for (const std::uint8_t b : head)
        expected.push_back(std::byte{b});
    expected.append_range(value);
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    std::array<std::byte, N> read{};
    auto r = cbor::structs::decode(encoded, read);
    if (encoded != expected || !r || read != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        auto cut = cbor::structs::decode(std::span{encoded}.first(kept), read);
        if (cut || cut.ec != cbor::errc::unexpected_end || cut.offset != kept)
            return false;
    }
    return true;
}

static_assert(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<0>({0x40}));
static_assert(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<23>({0x57}));
static_assert(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<24>({0x58, 0x18}));

// At run time the read copies the bytes as one block through a view of other bytes. The compiler allows no such
// view, so a read of bytes of std::uint8_t at compile time must take another path and still give the bytes.
static_assert([] {
    const std::array<std::uint8_t, 5> encoded{0x44, 0x01, 0x02, 0x03, 0x04};
    std::array<std::byte, 4> read{};
    auto r = cbor::structs::decode(encoded, read);
    return r && r.offset == encoded.size() && read == std::array{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
}());

template <class T> std::vector<std::byte> encoded_by_structs(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    return encoded;
}

}

// The heads of 2, 3 and 5 bytes at their two ends. The compiler has a limit of steps, so these run as a test.
TEST_CASE("a byte string of fixed size has the head of RFC 8949 for its count, comes back, and every cut fails")
{
    CHECK(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<255>({0x58, 0xff}));
    CHECK(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<256>({0x59, 0x01, 0x00}));
    CHECK(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<65535>({0x59, 0xff, 0xff}));
    CHECK(a_byte_string_of_fixed_size_has_the_head_comes_back_and_every_cut_fails<65536>({0x5a, 0x00, 0x01, 0x00, 0x00}));
}

// The byte strings h'' and h'01020304' of RFC 8949 Appendix A, read into a std::array of their size.
TEST_CASE("a std::array of bytes reads the byte strings of RFC 8949 Appendix A of its size")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        std::vector<std::byte> expected;
        if (!is_a_byte_string(row, expected))
            continue;
        CAPTURE(row.diagnostic);
        if (expected.empty()) {
            ++rows;
            std::array<std::byte, 0> read{};
            CHECK(cbor::structs::decode(row.encoded, read));
        } else if (expected.size() == 4) {
            ++rows;
            std::array<std::byte, 4> read{};
            auto r = cbor::structs::decode(row.encoded, read);
            CHECK(r);
            CHECK(std::ranges::equal(read, expected));
        }
    }
    CHECK(rows == 2);
}

// The owner decided that the type states the count: a byte string of another count is refused, and so is every
// other item of the same count. A std::array<std::uint8_t, N> stays the typed array of RFC 8746 with its tag, so
// the two types do not read each other.
TEST_CASE("a std::array of bytes refuses a byte string of another count and every item that is no byte string")
{
    const std::array<std::byte, 4> kept = bytes_that_count_up<4>();
    const std::vector<std::vector<std::byte>> refused{
        encoded_by_structs(bytes_that_count_up<3>()),
        encoded_by_structs(bytes_that_count_up<5>()),
        encoded_by_structs(std::string_view{"abcd"}),
        encoded_by_structs(std::array<std::uint8_t, 4>{0, 1, 2, 3}),
        encoded_by_structs(std::tuple<int, int, int, int>{0, 1, 2, 3}),
    };
    for (const std::vector<std::byte> &encoded : refused) {
        std::array<std::byte, 4> read = kept;
        auto r = cbor::structs::decode(encoded, read);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
        CHECK(r.offset == 0);
    }

    const std::vector<std::byte> typed = encoded_by_structs(std::array<std::uint8_t, 4>{0, 1, 2, 3});
    const std::vector<std::byte> tag_of_a_typed_array_of_uint8{std::byte{0xd8}, std::byte{0x40}};
    CHECK(std::ranges::equal(std::span{typed}.first(2), tag_of_a_typed_array_of_uint8));
    std::array<std::uint8_t, 4> numbers{};
    auto r = cbor::structs::decode(encoded_by_structs(kept), numbers);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
}

// The input may be bytes of std::uint8_t; the read gives the same std::byte values.
TEST_CASE("a std::array of bytes reads from bytes of std::uint8_t")
{
    const std::array<std::byte, 4> value = bytes_that_count_up<4>();
    const std::vector<std::byte> encoded = encoded_by_structs(value);
    std::vector<std::uint8_t> as_numbers;
    for (const std::byte b : encoded)
        as_numbers.push_back(std::to_integer<std::uint8_t>(b));
    std::array<std::byte, 4> read{};
    auto r = cbor::structs::decode(as_numbers, read);
    CHECK(r);
    CHECK(read == value);
}

namespace
{

// A sequence of byte strings of fixed size is an array of byte strings (RFC 8949, section 3.1): the head of the
// array with the count, then each byte string with its own head. Each kind of sequence comes back, and every cut
// of its bytes is an unexpected end at the place of the cut.
template <class Sequence> bool a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(const Sequence &value)
{
    const std::uint8_t head_of_an_array = 0x80;
    const std::uint8_t head_of_a_byte_string_of_four_bytes = 0x44;
    std::vector<std::byte> expected{static_cast<std::byte>(head_of_an_array + std::ranges::size(value))};
    for (const std::array<std::byte, 4> &key : value) {
        expected.push_back(std::byte{head_of_a_byte_string_of_four_bytes});
        expected.append_range(key);
    }
    const std::vector<std::byte> encoded = encoded_by_structs(value);
    Sequence read{};
    auto r = cbor::structs::decode(encoded, read);
    if (encoded != expected || !r || read != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        auto cut = cbor::structs::decode(std::span{encoded}.first(kept), read);
        if (cut || cut.ec != cbor::errc::unexpected_end || cut.offset != kept)
            return false;
    }
    return true;
}

}

TEST_CASE("each kind of sequence of byte strings of fixed size is an array of byte strings")
{
    const std::array<std::byte, 4> first = bytes_that_count_up<4>();
    const std::array<std::byte, 4> second{std::byte{0xff}, std::byte{0}, std::byte{0x80}, std::byte{7}};
    CHECK(a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(std::vector{first, second, first}));
    CHECK(a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(std::vector<std::array<std::byte, 4>>{}));
    CHECK(a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(std::deque{first, second}));
    CHECK(a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(std::list{second, first}));
    CHECK(a_sequence_of_keys_is_an_array_of_byte_strings_and_every_cut_fails(std::array{first, second, second}));

    const std::vector<std::array<std::byte, 4>> owned{first, second};
    CHECK(encoded_by_structs(std::span<const std::array<std::byte, 4>>{owned}) == encoded_by_structs(owned));
}

// An element of another count is refused at its own place, after the head of the array and the first element.
TEST_CASE("a sequence of byte strings of fixed size refuses an element of another count at its place")
{
    const std::tuple<std::array<std::byte, 4>, std::array<std::byte, 5>> wrong_second{bytes_that_count_up<4>(),
                                                                                      bytes_that_count_up<5>()};
    const std::vector<std::byte> encoded = encoded_by_structs(wrong_second);
    std::vector<std::array<std::byte, 4>> read;
    auto r = cbor::structs::decode(encoded, read);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    const std::size_t place_of_the_second = 1 + 1 + 4;
    CHECK(r.offset == place_of_the_second);
}
