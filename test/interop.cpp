// A second CBOR library reads what this library wrote. nlohmann/json is a plain decoder: it knows nothing of
// the types of this library, so what it gives back is what any decoder gets.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <optional>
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
    static constexpr cbor::tag tag{2001};
    std::uint16_t a;
    std::int8_t b;
    bool c;
};
struct outer {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    inner in;
    double price;
    std::int64_t big;
};
struct named {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    std::string_view name;
    bool ok;
};

struct wheel {
    static constexpr cbor::tag tag{2001};
    std::uint16_t diameter;
    float air_pressure;
};
struct car {
    static constexpr cbor::tag tag{2001};
    std::string make;
    std::uint8_t seats;
    std::vector<wheel> wheels;
};
struct lot {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    std::vector<car> cars;
    std::vector<std::string> notes;
};

struct holds_more_types {
    static constexpr cbor::tag tag{2001};
    std::array<std::uint16_t, 2> numbers;
    std::nullptr_t nothing;
    std::vector<std::byte> bytes;
    std::array<std::string, 2> names;
};

struct holds_optional_variant_and_map {
    static constexpr cbor::tag tag{2001};
    std::optional<std::string> absent;
    std::optional<std::string> present;
    std::variant<std::uint8_t, std::string> choice;
    std::map<std::string, std::uint16_t> named;
};

struct holds_a_pair_and_a_tuple {
    static constexpr cbor::tag tag{2001};
    std::pair<std::uint16_t, std::string> named;
    std::tuple<std::string, bool, std::string> mixed;
};

struct tagged_point {
    static constexpr cbor::tag tag{1703};
    std::uint16_t x;
    std::uint16_t y;
};
struct holds_tags {
    static constexpr cbor::tag tag{2001};
    tagged_point point;
    std::chrono::year_month_day day;
    std::set<std::uint16_t> numbers;
};

// Every struct of cbor::schema stands behind its tag. With its tag handler set to ignore, the other library
// gives the content of each tagged item.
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
    static constexpr cbor::tag tag{2001};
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

// The bytes of an archived struct are one data item that another library reads as the same array.
TEST_CASE("another library reads the bytes of an archived struct")
{
    const cbor::schema::archived<outer> archived{outer{70000, {65535, -128, true}, 1.5, -9000000000}};
    const std::span<const std::byte> bytes = archived.as_bytes();
    std::vector<std::uint8_t> encoded(bytes.size());
    std::ranges::transform(bytes, encoded.begin(), [](std::byte from) { return std::to_integer<std::uint8_t>(from); });
    const nlohmann::json read = read_by_the_other_library(encoded);
    REQUIRE(read.is_array());
    REQUIRE(read.size() == 4);
    CHECK(read[0] == 70000);
    CHECK(read[1][1] == -128);
    CHECK(read[3] == -9000000000);
}

