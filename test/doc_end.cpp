#include "appendix_a.hpp"

#include <cbor/doc_end.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct list_of_appendix_f {
    std::string title;
    bool is_a_syntax_error;
    std::vector<std::vector<std::byte>> items;
};

bool is_a_byte_in_hex(std::string_view word)
{
    const std::size_t digits_of_a_byte = 2;
    return word.size() == digits_of_a_byte && std::ranges::all_of(word, [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
}

// RFC 8949 Appendix F.1 gives each example list as a title that ends with a colon, then items of bytes in
// hex, separated by commas. The lists before "Subkind 1" have too little data; the lists from there on are
// syntax errors. The lists are read from the text of the RFC, so the test holds no byte of its own.
std::vector<list_of_appendix_f> lists_of_appendix_f()
{
    std::ifstream text{RFC8949_TEXT};
    std::string words;
    bool in_the_lists = false;
    for (std::string line; std::getline(text, line);) {
        if (line.contains("End of input in a head:"))
            in_the_lists = true;
        if (line.starts_with("Appendix G."))
            break;
        if (in_the_lists)
            words += line + ' ';
    }
    std::vector<list_of_appendix_f> lists;
    std::string title;
    bool is_a_syntax_error = false;
    bool reads_bytes = false;
    std::istringstream stream{words};
    const int base_of_hex = 16;
    for (std::string word; stream >> word;) {
        const bool ends_an_item = word.ends_with(',');
        if (ends_an_item)
            word.pop_back();
        if (word.ends_with(':')) {
            title += word;
            is_a_syntax_error = is_a_syntax_error || title.contains("Subkind 1");
            lists.push_back({title, is_a_syntax_error, {}});
            title.clear();
            reads_bytes = true;
        } else if (reads_bytes && is_a_byte_in_hex(word)) {
            std::vector<std::vector<std::byte>> &items = lists.back().items;
            if (items.empty())
                items.emplace_back();
            unsigned value = 0;
            std::from_chars(std::to_address(word.begin()), std::to_address(word.end()), value, base_of_hex);
            items.back().push_back(static_cast<std::byte>(value));
            if (ends_an_item)
                items.emplace_back();
        } else {
            reads_bytes = false;
            title += word + ' ';
        }
    }
    std::erase_if(lists, [](list_of_appendix_f &list) {
        std::erase_if(list.items, [](const std::vector<std::byte> &item) { return item.empty(); });
        return list.items.empty();
    });
    return lists;
}

bool starts_with_a_head_of_indefinite_length(const std::vector<std::byte> &item)
{
    const std::array<std::byte, 4> heads{std::byte{0x5f}, std::byte{0x7f}, std::byte{0x9f}, std::byte{0xbf}};
    return std::ranges::contains(heads, item.front());
}

struct note {
    std::string text;
    std::vector<std::uint32_t> numbers;
};

struct reading {
    std::uint32_t sensor;
    double value;
    std::array<std::byte, 8> key;
};

}
CBOR_DEFINE_TYPE_MEMBERS(reading, 2001);

// The end of an item is where the next item of a CBOR sequence starts (RFC 8742, section 2). Each example of
// RFC 8949 Appendix A that the library reads is one whole item, so the end is its size, and bytes behind it
// do not move the end.
TEST_CASE("doc_end gives the size of each example of RFC 8949 Appendix A, with and without bytes behind it")
{
    const std::vector<example> examples = examples_of_appendix_a();
    REQUIRE_FALSE(examples.empty());
    for (const example &e : examples) {
        CAPTURE(e.diagnostic);
        auto r = cbor::doc_end(e.encoded);
        if (e.diagnostic.contains('_')) {
            CHECK(r.ec == cbor::errc::indefinite_length);
            continue;
        }
        CHECK(r.ec == cbor::errc{});
        CHECK(r.offset == e.encoded.size());
        std::vector<std::byte> followed = e.encoded;
        followed.append_range(e.encoded);
        auto f = cbor::doc_end(followed);
        CHECK(f.ec == cbor::errc{});
        CHECK(f.offset == e.encoded.size());
    }
}

// A CBOR item is self-delimiting, so no cut of a whole item is a whole item: each cut must say that the
// bytes end too soon, at the end of the bytes, and never give a size.
TEST_CASE("doc_end says unexpected_end for every cut of each example of RFC 8949 Appendix A")
{
    for (const example &e : examples_of_appendix_a()) {
        if (e.diagnostic.contains('_'))
            continue;
        CAPTURE(e.diagnostic);
        for (std::size_t size = 0; size < e.encoded.size(); ++size) {
            CAPTURE(size);
            const std::span<const std::byte> cut = std::span{e.encoded}.first(size);
            auto r = cbor::doc_end(cut);
            CHECK(r.ec == cbor::errc::unexpected_end);
            CHECK(r.offset == size);
        }
    }
}

// Appendix F of RFC 8949 lists inputs that are not well-formed. A size for one of them would make a reader of a
// sequence start the next item in the middle of this one. The library refuses indefinite length, so an
// item that starts with such a head gives that error first.
TEST_CASE("doc_end gives an error for each example of RFC 8949 Appendix F")
{
    const std::vector<list_of_appendix_f> lists = lists_of_appendix_f();
    const std::size_t lists_in_appendix_f = 14;
    REQUIRE(lists.size() == lists_in_appendix_f);
    for (const list_of_appendix_f &list : lists) {
        CAPTURE(list.title);
        for (const std::vector<std::byte> &item : list.items) {
            CAPTURE(item.size());
            CAPTURE(std::to_integer<unsigned>(item.front()));
            auto r = cbor::doc_end(item);
            CHECK_FALSE(r);
            if (starts_with_a_head_of_indefinite_length(item) || list.title.contains("Indefinite-length"))
                CHECK(r.ec == cbor::errc::indefinite_length);
            else if (list.is_a_syntax_error)
                CHECK(r.ec == cbor::errc::not_well_formed);
            else
                CHECK(r.ec == cbor::errc::unexpected_end);
        }
    }
}

// An empty sequence of bytes is an empty CBOR sequence (RFC 8742, section 2), so it holds no item to end.
TEST_CASE("doc_end says unexpected_end for no bytes")
{
    const std::vector<std::byte> none;
    auto r = cbor::doc_end(none);
    CHECK(r.ec == cbor::errc::unexpected_end);
    CHECK(r.offset == 0);
}

// A count that claims more items or bytes than the input holds must end the walk at once, and not count down
// through the claim.
TEST_CASE("doc_end says unexpected_end for a count of 2^64 - 1 items or bytes")
{
    for (const std::byte initial_byte : {std::byte{0x5b}, std::byte{0x7b}, std::byte{0x9b}, std::byte{0xbb}}) {
        CAPTURE(std::to_integer<unsigned>(initial_byte));
        std::vector<std::byte> encoded{initial_byte};
        const std::size_t bytes_of_the_count = 8;
        encoded.insert(encoded.end(), bytes_of_the_count, std::byte{0xff});
        encoded.push_back(std::byte{0x00});
        auto r = cbor::doc_end(encoded);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == encoded.size());
    }
}

// The walk counts the items that are still open and does not call itself, so a nesting that is deeper than
// any stack still gives its size.
TEST_CASE("doc_end gives the size of an item nested 100000 deep in arrays, tags and maps")
{
    const std::size_t depth = 100000;
    const std::byte zero{0x00};
    SUBCASE("arrays")
    {
        std::vector<std::byte> encoded(depth, std::byte{0x81});
        encoded.push_back(zero);
        auto r = cbor::doc_end(encoded);
        CHECK(r.ec == cbor::errc{});
        CHECK(r.offset == encoded.size());
    }
    SUBCASE("tags")
    {
        std::vector<std::byte> encoded(depth, std::byte{0xc0});
        encoded.push_back(zero);
        auto r = cbor::doc_end(encoded);
        CHECK(r.ec == cbor::errc{});
        CHECK(r.offset == encoded.size());
    }
    SUBCASE("maps, each the value of the map before it")
    {
        std::vector<std::byte> encoded;
        for (std::size_t level = 0; level < depth; ++level) {
            encoded.push_back(std::byte{0xa1});
            encoded.push_back(zero);
        }
        encoded.push_back(zero);
        auto r = cbor::doc_end(encoded);
        CHECK(r.ec == cbor::errc{});
        CHECK(r.offset == encoded.size());
    }
}

// The use of doc_end: a sequence of items, one behind the other, is cut into its items, and each item is
// read on its own. The items are written by both writers of the library.
TEST_CASE("doc_end walks a CBOR sequence of items written by cbor::structs and cbor::schema")
{
    const std::vector<note> notes{{"first", {1, 2, 3}}, {"", {}}, {"third", {4294967295}}};
    const std::vector<reading> readings{{7, 0.5, {}}, {8, -1.25, {std::byte{0x01}}}};
    std::vector<std::byte> sequence;
    for (const note &n : notes)
        cbor::structs::encode(sequence, n);
    for (const reading &r : readings)
        cbor::schema::encode(sequence, r);

    std::span<const std::byte> rest{sequence};
    for (const note &expected : notes) {
        auto end = cbor::doc_end(rest);
        REQUIRE(end);
        note read{};
        auto r = cbor::structs::decode(rest.first(end.offset), read);
        REQUIRE(r);
        CHECK(r.offset == end.offset);
        CHECK(read.text == expected.text);
        CHECK(read.numbers == expected.numbers);
        rest = rest.subspan(end.offset);
    }
    for (const reading &expected : readings) {
        auto end = cbor::doc_end(rest);
        REQUIRE(end);
        reading read{};
        auto r = cbor::schema::decode(rest.first(end.offset), read);
        REQUIRE(r);
        CHECK(read.sensor == expected.sensor);
        CHECK(read.value == expected.value);
        CHECK(read.key == expected.key);
        rest = rest.subspan(end.offset);
    }
    CHECK(rest.empty());
}

// The end of an item is known at compile time when the bytes are, so a constant can hold it.
TEST_CASE("doc_end runs at compile time")
{
    constexpr std::array encoded{std::byte{0x82}, std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};
    constexpr cbor::decode_result end = cbor::doc_end(encoded);
    const std::size_t size_of_the_array = 3;
    CHECK(end.ec == cbor::errc{});
    CHECK(end.offset == size_of_the_array);
}
