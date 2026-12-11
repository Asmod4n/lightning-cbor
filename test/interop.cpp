// A second CBOR library reads what this library wrote, and this library reads what the second one wrote.
// nlohmann/json is a plain decoder and encoder: it knows nothing of the types of this library.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <optional>
#include <ranges>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <tuple>
#include <vector>

namespace
{

struct inner {
    std::uint16_t a;
    std::int8_t b;
    bool c;
};
struct outer {
    std::uint32_t id;
    inner in;
    double price;
    std::int64_t big;
};
struct named {
    std::uint32_t id;
    std::string_view name;
    bool ok;
};

struct wheel {
    std::uint16_t diameter;
    float air_pressure;
};
struct car {
    std::string make;
    std::uint8_t seats;
    std::vector<wheel> wheels;
};
struct lot {
    std::uint32_t id;
    std::vector<car> cars;
    std::vector<std::string> notes;
};

struct holds_more_types {
    std::array<std::uint16_t, 2> numbers;
    std::nullptr_t nothing;
    std::vector<std::byte> bytes;
    std::array<std::string, 2> names;
};

struct holds_optional_variant_and_map {
    std::optional<std::string> absent;
    std::optional<std::string> present;
    std::variant<std::uint8_t, std::string> choice;
    std::map<std::string, std::uint16_t> named;
};

struct holds_a_pair_and_a_tuple {
    std::pair<std::uint16_t, std::string> named;
    std::tuple<std::string, bool, std::string> mixed;
};

struct tagged_point {
    std::uint16_t x;
    std::uint16_t y;
};
struct holds_tags {
    tagged_point point;
    std::chrono::year_month_day day;
    std::set<std::uint16_t> numbers;
};

// Every struct of cbor::schema stands behind its tag. With its tag handler set to ignore, the other library
// gives the content of each tagged item.

}
CBOR_DEFINE_TYPE_MEMBERS(inner, 2001);
CBOR_DEFINE_TYPE_MEMBERS(outer, 2001);
CBOR_DEFINE_TYPE_MEMBERS(named, 2001);
CBOR_DEFINE_TYPE_MEMBERS(wheel, 2001);
CBOR_DEFINE_TYPE_MEMBERS(car, 2001);
CBOR_DEFINE_TYPE_MEMBERS(lot, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_more_types, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_optional_variant_and_map, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_a_pair_and_a_tuple, 2001);
CBOR_DEFINE_TYPE_MEMBERS(tagged_point, 1703);
CBOR_DEFINE_TYPE_MEMBERS(holds_tags, 2001);
namespace
{

nlohmann::json read_by_the_other_library(const std::vector<std::uint8_t> &encoded)
{
    return nlohmann::json::from_cbor(encoded, true, true, nlohmann::json::cbor_tag_handler_t::ignore);
}

// The other library keeps the number of a tag only before a byte string, as the subtype of that byte string,
// and refuses every other tag in this mode. So it gets the content of the tag of the struct, which is one
// data item of its own (RFC 8949, section 3.4). The tag number 2001 has a head of three bytes.
nlohmann::json read_with_the_tags_of_the_byte_strings(const std::vector<std::uint8_t> &encoded)
{
    constexpr std::size_t size_of_the_tag_head = 3;
    return nlohmann::json::from_cbor(std::span{encoded}.subspan(size_of_the_tag_head), true, true,
                                     nlohmann::json::cbor_tag_handler_t::store);
}

}

// cbor::schema writes each number in the width of its type. The other library must still give each member back
// as a value of its own, with the right number.
TEST_CASE("another library reads each member of what cbor::schema wrote")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, outer{70000, {65535, -128, true}, 1.5, -9000000000});
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.is_array());
    REQUIRE(read.size() == 4);
    CHECK(read[0] == 70000);
    REQUIRE(read[1].is_array());
    CHECK(read[1][0] == 65535);
    CHECK(read[1][1] == -128);
    CHECK(read[1][2] == true);
    CHECK(read[2] == 1.5);
    CHECK(read[3] == -9000000000);
}

TEST_CASE("another library reads a struct of cbor::structs as a map of its member names")
{
    std::vector<std::uint8_t> encoded;
    cbor::structs::encode(encoded, named{7, "a name", true});
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.is_object());
    CHECK(read["id"] == 7);
    CHECK(read["name"] == "a name");
    CHECK(read["ok"] == true);
}

// A struct with texts and arrays is an array of its fixed members, a table of offsets and its dynamic members.
// The other library must give each of them back as a value of its own; the offsets are plain numbers to it.
TEST_CASE("another library reads each dynamic member of what cbor::schema wrote")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, lot{7, {{"Toyota", 5, {{17, 2.5F}, {18, 2.25F}}}, {"", 2, {}}}, {"a note"}});
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.is_array());
    // One fixed member, two entries of the table and two dynamic members.
    REQUIRE(read.size() == 5);
    CHECK(read[0] == 7);
    CHECK(read[1].is_number_unsigned());
    CHECK(read[2].is_number_unsigned());
    const nlohmann::json &cars = read[3];
    REQUIRE(cars.is_array());
    REQUIRE(cars.size() == 2);
    REQUIRE(cars[0].size() == 2);
    REQUIRE(cars[1].size() == 2);
    const nlohmann::json &first = cars[1][0];
    REQUIRE(first.size() == 5);
    CHECK(first[0] == 5);
    CHECK(first[3] == "Toyota");
    REQUIRE(first[4].size() == 2);
    CHECK(first[4][1][0] == 18);
    CHECK(first[4][1][1] == 2.25);
    const nlohmann::json &second = cars[1][1];
    CHECK(second[0] == 2);
    CHECK(second[3] == "");
    CHECK(second[4].empty());
    REQUIRE(read[4].size() == 2);
    CHECK(read[4][1][0] == "a note");
}

// A std::array of numbers is a typed array of RFC 8746, null is null, a std::vector of std::byte is a byte string, and a
// std::array of texts is a pair of a table and the texts.
TEST_CASE("another library reads a std::array, null and a byte string of what cbor::schema wrote")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, holds_more_types{{7, 65535}, nullptr, {std::byte{1}, std::byte{255}}, {"a", "bc"}});
    const nlohmann::json read = read_with_the_tags_of_the_byte_strings(encoded);
    // Two fixed members, two entries of the table and two dynamic members.
    REQUIRE(read.size() == 6);
    // A std::array of uint16 is a typed array: tag 69 of RFC 8746 and the numbers in little endian.
    CHECK(read[0] == nlohmann::json::binary({7, 0, 255, 255}, 69));
    CHECK(read[1].is_null());
    CHECK(read[4] == nlohmann::json::binary({1, 255}));
    REQUIRE(read[5].size() == 2);
    CHECK(read[5][1] == nlohmann::json::array({"a", "bc"}));
}

namespace
{

template <class E> struct holds_a_typed_array {
    std::vector<E> values;
};

template <class E> std::uint64_t the_tag_that_the_other_library_reads()
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, holds_a_typed_array<E>{{E{1}, E{2}}});
    const nlohmann::json read = read_with_the_tags_of_the_byte_strings(encoded);
    REQUIRE(read.size() == 2);
    REQUIRE(read[1].is_binary());
    REQUIRE(read[1].get_binary().size() == 2 * sizeof(E));
    return read[1].get_binary().subtype();
}

}
template <class E> struct cbor::describe_members<holds_a_typed_array<E>> {
    static constexpr std::uint64_t tag_number{2001};
};

// The tag of each element type, as the table of RFC 8746 section 4 lists it for little endian (one byte has
// one tag only). The expectation is written from the RFC and not from the library.
TEST_CASE("another library reads the tag of RFC 8746 for each element type of a typed array")
{
    CHECK(the_tag_that_the_other_library_reads<std::uint8_t>() == 64);
    CHECK(the_tag_that_the_other_library_reads<std::uint16_t>() == 69);
    CHECK(the_tag_that_the_other_library_reads<std::uint32_t>() == 70);
    CHECK(the_tag_that_the_other_library_reads<std::uint64_t>() == 71);
    CHECK(the_tag_that_the_other_library_reads<std::int8_t>() == 72);
    CHECK(the_tag_that_the_other_library_reads<std::int16_t>() == 77);
    CHECK(the_tag_that_the_other_library_reads<std::int32_t>() == 78);
    CHECK(the_tag_that_the_other_library_reads<std::int64_t>() == 79);
    CHECK(the_tag_that_the_other_library_reads<float>() == 85);
    CHECK(the_tag_that_the_other_library_reads<double>() == 86);
}

// An empty optional is null and a full one is its value; a variant is an array of its index and its value; a
// map with texts as keys is a pair of a table and a CBOR map. The four members stand after their four entries.
TEST_CASE("another library reads an optional, a variant and a map of what cbor::schema wrote")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, holds_optional_variant_and_map{{}, "here", std::string{"chosen"}, {{"a", 5}, {"bc", 6}}});
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.size() == 8);
    CHECK(read[4].is_null());
    CHECK(read[5] == "here");
    CHECK(read[6] == nlohmann::json::array({1, "chosen"}));
    REQUIRE(read[7].size() == 2);
    REQUIRE(read[7][1].is_object());
    CHECK(read[7][1]["a"] == 5);
    CHECK(read[7][1]["bc"] == 6);
}

// A std::pair and a std::tuple are arrays of their elements in the order of the declaration, so the other
// library gives the elements back at the index that std::get takes.
TEST_CASE("another library reads the elements of a pair and of a tuple in their order")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, holds_a_pair_and_a_tuple{{7, "a"}, {"b", true, "c"}});
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.size() == 4);
    CHECK(read[2] == nlohmann::json::array({7, "a"}));
    CHECK(read[3] == nlohmann::json::array({"b", true, "c"}));
}

// A tag changes nothing of its content for a plain decoder: with its tag handler set to ignore, the other
// library gives the content of each tagged item back: the struct as its array, the date as its days since
// 1970-01-01 and the set as its array. The other library refuses the tags 0 to 5 with any handler, so it does
// not read a std::chrono::sys_seconds, which is tag 1; that tag has no check by another library here.
TEST_CASE("another library reads the content of each tagged item of what cbor::schema wrote")
{
    std::vector<std::uint8_t> encoded;
    cbor::schema::encode(encoded, holds_tags{{3, 4}, std::chrono::year{1970} / std::chrono::January / 11, {7, 65535}});
    const nlohmann::json read =
        nlohmann::json::from_cbor(encoded, true, true, nlohmann::json::cbor_tag_handler_t::ignore);
    REQUIRE(read.size() == 4);
    CHECK(read[0] == nlohmann::json::array({3, 4}));
    CHECK(read[1] == 10);
    CHECK(read[3] == nlohmann::json::array({7, 65535}));
}

namespace
{

struct read_from_the_other_library {
    std::uint64_t in_the_head;
    std::uint64_t of_one_byte;
    std::uint64_t of_two_bytes;
    std::uint64_t of_four_bytes;
    std::uint64_t of_eight_bytes;
    std::int64_t negative;
    double of_single_precision;
    double of_double_precision;
    bool yes;
    bool no;
    std::nullptr_t nothing;
    std::string text;
    std::vector<std::string> texts;
    std::map<std::string, std::int64_t> nested;
    std::optional<std::uint32_t> absent;
};

// The read passes the value of a key that the struct does not have. Arrays inside arrays show that the pass
// does not use the stack once for each level.
nlohmann::json arrays_inside_arrays(std::size_t depth)
{
    nlohmann::json value = nlohmann::json::array();
    for (std::size_t level = 0; level < depth; ++level)
        value = nlohmann::json::array({std::move(value)});
    return value;
}

struct three_numbers {
    double not_a_number;
    double greatest;
    double least;
};

std::vector<std::byte> written_by_the_other_library(const nlohmann::json &value)
{
    const std::vector<std::uint8_t> written = nlohmann::json::to_cbor(value);
    std::vector<std::byte> bytes(written.size());
    std::ranges::transform(written, bytes.begin(), [](std::uint8_t from) { return std::byte{from}; });
    return bytes;
}

}

// The other library writes each integer in its shortest form, a float in 32 bits where that keeps the value,
// and the keys in its own order. cbor::structs::decode reads all of it into the widest types, finds each
// member by its name, passes a key that the struct does not have, and leaves an optional empty for a key that
// the message does not have.
TEST_CASE("cbor::structs reads a map that another library wrote")
{
    const nlohmann::json value{{"in_the_head", 23},
                               {"of_one_byte", 255},
                               {"of_two_bytes", 65535},
                               {"of_four_bytes", 4294967295U},
                               {"of_eight_bytes", 18446744073709551615U},
                               {"negative", -9000000000},
                               {"of_single_precision", 1.5},
                               {"of_double_precision", 1.1},
                               {"yes", true},
                               {"no", false},
                               {"nothing", nullptr},
                               {"text", "a text"},
                               {"texts", {"a", "bc"}},
                               {"nested", {{"x", 1}, {"y", -2}}},
                               {"a key that the struct does not have", {1, {2, 3}, "x"}},
                               {"a value of 1000 arrays, one inside the other", arrays_inside_arrays(1000)}};
    const std::vector<std::byte> encoded = written_by_the_other_library(value);
    read_from_the_other_library read{};
    read.absent = 7;
    auto r = cbor::structs::decode(encoded, read);
    REQUIRE(r);
    CHECK(r.offset == encoded.size());
    CHECK(read.in_the_head == 23);
    CHECK(read.of_one_byte == 255);
    CHECK(read.of_two_bytes == 65535);
    CHECK(read.of_four_bytes == 4294967295U);
    CHECK(read.of_eight_bytes == 18446744073709551615U);
    CHECK(read.negative == -9000000000);
    CHECK(read.of_single_precision == 1.5);
    CHECK(read.of_double_precision == 1.1);
    CHECK(read.yes);
    CHECK_FALSE(read.no);
    CHECK(read.text == "a text");
    CHECK(read.texts == std::vector<std::string>{"a", "bc"});
    CHECK(read.nested == std::map<std::string, std::int64_t>{{"x", 1}, {"y", -2}});
    CHECK_FALSE(read.absent.has_value());

    std::int64_t y = 0;
    auto by_path = cbor::at_path<"$.nested.y">(encoded, y);
    CHECK(by_path);
    CHECK(y == -2);
    std::string second;
    auto by_index = cbor::at_path<"$.texts[1]">(encoded, second);
    CHECK(by_index);
    CHECK(second == "bc");
}

// The other library writes a NaN and an infinity in half precision. A double takes each of them.
TEST_CASE("cbor::structs reads a NaN and an infinity that another library wrote in half precision")
{
    const std::vector<std::byte> encoded = written_by_the_other_library(
        nlohmann::json{{"not_a_number", std::numeric_limits<double>::quiet_NaN()},
                       {"greatest", std::numeric_limits<double>::infinity()},
                       {"least", -std::numeric_limits<double>::infinity()}});
    three_numbers read{};
    auto r = cbor::structs::decode(encoded, read);
    REQUIRE(r);
    CHECK(std::isnan(read.not_a_number));
    CHECK(read.greatest == std::numeric_limits<double>::infinity());
    CHECK(read.least == -std::numeric_limits<double>::infinity());
}

// The other library writes a byte string with a subtype as a tag and then the byte string. This library
// reads it as a tagged item of that number, and refuses it as a tagged item of another number.
TEST_CASE("cbor::structs reads a tagged byte string that another library wrote")
{
    const std::vector<std::byte> encoded =
        written_by_the_other_library(nlohmann::json::binary({1, 2, 255}, 1703));
    cbor::tagged_item<std::vector<std::byte>, 1703> read{};
    auto r = cbor::structs::decode(encoded, read);
    REQUIRE(r);
    CHECK(read.content == std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{255}});
    cbor::tagged_item<std::vector<std::byte>, 1704> of_another_number{};
    auto wrong = cbor::structs::decode(encoded, of_another_number);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == cbor::errc::incorrect_type);

    // The other library writes the tag 6 with one following byte, which is not the shortest head of that
    // number. The read of cbor::structs takes every width of a head.
    const std::vector<std::byte> with_a_small_tag = written_by_the_other_library(nlohmann::json::binary({7}, 6));
    cbor::tagged_item<std::vector<std::byte>, 6> small{};
    auto s = cbor::structs::decode(with_a_small_tag, small);
    REQUIRE(s);
    CHECK(small.content == std::vector<std::byte>{std::byte{7}});
}

// The other library writes a byte string with a subtype as a tag and then the byte string. A std::variant of
// tagged items reads it into the alternative with that number, also where the head of the tag is wider than
// its shortest form, and the other library reads what the variant wrote as the same byte string and subtype.
TEST_CASE("a variant of cbor::structs reads and writes the tagged byte strings of another library")
{
    using bytes = std::vector<std::byte>;
    using tagged = std::variant<cbor::tagged_item<bytes, 1703>, cbor::tagged_item<bytes, 1704>, cbor::tagged_item<bytes, 6>>;
    tagged read;
    auto first = cbor::structs::decode(written_by_the_other_library(nlohmann::json::binary({1, 2}, 1704)), read);
    REQUIRE(first);
    REQUIRE(read.index() == 1);
    CHECK(std::get<1>(read).content == bytes{std::byte{1}, std::byte{2}});
    auto with_a_wide_head = cbor::structs::decode(written_by_the_other_library(nlohmann::json::binary({7}, 6)), read);
    REQUIRE(with_a_wide_head);
    REQUIRE(read.index() == 2);
    CHECK(std::get<2>(read).content == bytes{std::byte{7}});
    auto of_another_number = cbor::structs::decode(written_by_the_other_library(nlohmann::json::binary({7}, 1705)), read);
    CHECK(of_another_number.ec == cbor::errc::incorrect_type);
    CHECK(of_another_number.offset == 0);

    std::vector<std::uint8_t> written;
    cbor::structs::encode(written, tagged{cbor::tagged_item<bytes, 1703>{{std::byte{9}, std::byte{8}}}});
    const nlohmann::json by_the_other_library =
        nlohmann::json::from_cbor(written, true, true, nlohmann::json::cbor_tag_handler_t::store);
    CHECK(by_the_other_library == nlohmann::json::binary({9, 8}, 1703));
}

// The decode of cbor::structs says that it passes tag 55799 of self-described CBOR at the start. The other
// library writes that tag before a byte string; its head is then put before items that this library wrote,
// once and twice. A cut inside the tags and a wrong item behind them are errors with their place.
TEST_CASE("cbor::structs reads self-described CBOR that another library wrote")
{
    constexpr std::uint64_t self_described = 55799;
    const std::vector<std::uint8_t> payload{1, 2, 3};
    const std::vector<std::uint8_t> written =
        nlohmann::json::to_cbor(nlohmann::json::binary(payload, self_described));
    std::vector<std::byte> content;
    auto as_bytes = [](std::uint8_t from) { return std::byte{from}; };
    std::vector<std::byte> of_the_other_library(std::from_range, written | std::views::transform(as_bytes));
    auto r = cbor::structs::decode(of_the_other_library, content);
    REQUIRE(r);
    CHECK(r.offset == written.size());
    CHECK(content == std::vector<std::byte>(std::from_range, payload | std::views::transform(as_bytes)));

    std::vector<std::byte> plain_payload;
    cbor::structs::encode(plain_payload, content);
    const std::size_t size_of_the_tag = of_the_other_library.size() - plain_payload.size();
    const std::vector<std::byte> tag(of_the_other_library.begin(),
                                     of_the_other_library.begin() + static_cast<std::ptrdiff_t>(size_of_the_tag));

    const std::map<std::string, std::int32_t> value{{"a", -2}, {"b", 70000}};
    std::vector<std::byte> item;
    cbor::structs::encode(item, value);
    for (std::size_t tags = 1; tags <= 2; ++tags) {
        std::vector<std::byte> tagged;
        for (std::size_t i = 0; i < tags; ++i)
            tagged.append_range(tag);
        tagged.append_range(item);
        tagged.push_back(std::byte{0});
        std::map<std::string, std::int32_t> read;
        auto of_the_tagged = cbor::structs::decode(tagged, read);
        REQUIRE(of_the_tagged);
        CHECK(of_the_tagged.offset == tags * tag.size() + item.size());
        CHECK(read == value);

        // The view of a text points behind the tag into the same bytes.
        std::vector<std::byte> text = tagged;
        text.resize(tags * tag.size());
        cbor::structs::encode(text, std::string_view{"self-described"});
        std::string_view view;
        auto of_the_text = cbor::structs::decode(text, view);
        REQUIRE(of_the_text);
        CHECK(view == "self-described");

        // Every cut is an error at the end of the bytes, and the value is empty again.
        for (std::size_t kept = 0; kept < tags * tag.size() + item.size(); ++kept) {
            const std::vector<std::byte> cut(tagged.begin(), tagged.begin() + static_cast<std::ptrdiff_t>(kept));
            std::map<std::string, std::int32_t> of_the_cut{{"old", 7}};
            auto refused = cbor::structs::decode(cut, of_the_cut);
            CHECK(refused.ec == cbor::errc::unexpected_end);
            CHECK(refused.offset == kept);
            CHECK(of_the_cut.empty());
        }

        // An item of another type behind the tags is refused at its own place.
        std::uint32_t number = 5;
        auto of_another_type = cbor::structs::decode(tagged, number);
        CHECK(of_another_type.ec == cbor::errc::incorrect_type);
        CHECK(of_another_type.offset == tags * tag.size());
        CHECK(number == 0);
    }
}
