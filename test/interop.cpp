// nlohmann/json is a second CBOR library, and it knows nothing of the types of this one. Each row is a value and the JSON
// value that the other library gives for it, or that it writes.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "ways.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>

namespace
{

using nlohmann::json;
using handler = json::cbor_tag_handler_t;
using ways::bytes;
using ways::errc;

struct engine {
    std::uint16_t cc;
    float ratio;
    bool operator==(const engine &) const = default;
};
struct car {
    std::string make;
    std::uint8_t seats;
    std::vector<engine> engines;
    std::optional<std::int64_t> absent;
    bool operator==(const car &) const = default;
};

}
CBOR_DEFINE_TYPE(engine, 2601);
CBOR_DEFINE_TYPE(car, 2602);
namespace
{

// The other library passes a tag, or it keeps the number of a tag before a byte string and refuses every other tag.
json read_by_the_other_library(const bytes &item, handler tags)
{
    std::vector<std::uint8_t> numbers;
    for (const std::byte one : item)
        numbers.push_back(std::to_integer<std::uint8_t>(one));
    return json::from_cbor(numbers, true, true, tags);
}
bytes written_by_the_other_library(const json &value)
{
    bytes item;
    for (const std::uint8_t one : json::to_cbor(value))
        item.push_back(std::byte{one});
    return item;
}
template <class T> json from_structs(const T &value, handler tags = handler::ignore)
{
    return read_by_the_other_library(ways::encoded(value), tags);
}
template <class T> json from_schema(const T &value, handler tags = handler::ignore)
{
    return read_by_the_other_library(ways::schema_item(value), tags);
}

}

TEST_CASE("the other library reads what cbor::structs and cbor::schema wrote")
{
    const car one{"Toyota", 5, {{17, 2.5F}, {18, 2.25F}}, std::nullopt};
    CHECK(from_structs(one) == json{{"make", "Toyota"}, {"seats", 5}, {"engines", {{{"cc", 17}, {"ratio", 2.5}}, {{"cc", 18}, {"ratio", 2.25}}}}});
    // A place in a table is a plain number.
    const json by_schema = from_schema(one);
    REQUIRE(by_schema.size() == 7);
    CHECK(by_schema[0] == 5);
    CHECK((by_schema[1].is_number_unsigned() && by_schema[2].is_number_unsigned() && by_schema[3].is_number_unsigned()));
    CHECK(by_schema[4] == "Toyota");
    CHECK(by_schema[5] == json{{17, 2.5}, {18, 2.25}});
    CHECK(by_schema[6].is_null());
    CHECK(from_schema(std::vector<std::string>{"a", "bc"})[1] == json{"a", "bc"});
    CHECK(from_schema(std::array<std::string, 2>{"a", "bc"})[1] == json{"a", "bc"});
    CHECK(from_schema(std::map<std::string, std::uint16_t>{{"a", 5}, {"bc", 6}})[1] == json{{"a", 5}, {"bc", 6}});
    CHECK(from_schema(std::variant<std::uint8_t, std::string>{"chosen"}) == json{1, "chosen"});
    CHECK(from_schema(std::optional<std::string>{"here"}) == "here");
    CHECK(from_schema(std::tuple<std::string, bool, std::int64_t>{"b", true, -9000000000}) == json{"b", true, -9000000000});
    CHECK(from_schema(std::chrono::year{1970} / 1 / 11) == 10);
    CHECK(from_schema(std::set<std::uint16_t>{7, 65535}) == json{7, 65535});
    CHECK(from_schema(bytes{std::byte{1}, std::byte{255}}) == json::binary({1, 255}));

    // The tag of each type of number in RFC 8746, section 4, for little endian. A type of one byte has one tag.
    const auto tag_of = []<class E>(E) { return from_schema(std::vector<E>{E{1}, E{2}}, handler::store).get_binary().subtype(); };
    CHECK(tag_of(std::uint8_t{}) == 64);
    CHECK(tag_of(std::uint16_t{}) == 69);
    CHECK(tag_of(std::uint32_t{}) == 70);
    CHECK(tag_of(std::uint64_t{}) == 71);
    CHECK(tag_of(std::int8_t{}) == 72);
    CHECK(tag_of(std::int16_t{}) == 77);
    CHECK(tag_of(std::int32_t{}) == 78);
    CHECK(tag_of(std::int64_t{}) == 79);
    CHECK(tag_of(float{}) == 85);
    CHECK(tag_of(double{}) == 86);
    CHECK(from_schema(std::array<std::uint16_t, 2>{7, 65535}, handler::store) == json::binary({7, 0, 255, 255}, 69));
    CHECK(from_structs(cbor::tagged_item<bytes, 1703>{{std::byte{9}}}, handler::store) == json::binary({9}, 1703));
}

namespace
{

struct with_every_kind {
    std::vector<std::uint64_t> numbers;
    std::int64_t negative;
    std::vector<double> floats;
    bool yes;
    std::nullptr_t nothing;
    std::map<std::string, std::int64_t> nested;
    std::vector<std::string> texts;
    std::optional<std::uint32_t> absent;
    bool operator==(const with_every_kind &) const = default;
};

}

TEST_CASE("cbor::structs reads what the other library wrote")
{
    const double infinity = std::numeric_limits<double>::infinity();
    json arrays_inside_arrays = json::array();
    for (int depth = 0; depth < 1000; ++depth)
        arrays_inside_arrays = json::array({std::move(arrays_inside_arrays)});
    const json map{{"numbers", {23, 255, 65535, 4294967295U, 18446744073709551615U}},
                   {"negative", -9000000000},
                   {"floats", {1.5, 1.1, infinity, -infinity}},
                   {"yes", true},
                   {"nothing", nullptr},
                   {"nested", {{"x", 1}, {"y", -2}}},
                   {"texts", {"a", "bc"}},
                   {"a key that the struct does not have", {1, {2, 3}, "x"}},
                   {"1000 arrays, one inside the other", arrays_inside_arrays}};
    ways::structs_read(written_by_the_other_library(map), with_every_kind{{23, 255, 65535, 4294967295U, 18446744073709551615U},
                                                                          -9000000000,
                                                                          {1.5, 1.1, infinity, -infinity},
                                                                          true,
                                                                          nullptr,
                                                                          {{"x", 1}, {"y", -2}},
                                                                          {"a", "bc"},
                                                                          std::nullopt});

    // The other library writes the number of a small tag in a byte of its own, which is a longer head than needed.
    using first = cbor::tagged_item<bytes, 1703>;
    using small = cbor::tagged_item<bytes, 6>;
    using either = std::variant<first, small>;
    const bytes content{std::byte{1}, std::byte{255}};
    const bytes with_1703 = written_by_the_other_library(json::binary({1, 255}, 1703));
    const bytes with_6 = written_by_the_other_library(json::binary({1, 255}, 6));
    ways::structs_read(with_1703, first{content});
    ways::structs_read(with_6, small{content});
    ways::structs_read(with_1703, either{first{content}});
    ways::structs_read(with_6, either{small{content}});
    ways::structs_refuse<first>(with_6, errc::incorrect_type, 0);
    ways::structs_refuse<either>(written_by_the_other_library(json::binary({1, 255}, 1705)), errc::incorrect_type, 0);
    bytes read;
    CHECK(cbor::structs::decode(written_by_the_other_library(json::binary({1, 255}, 55799)), read));
    CHECK(read == content);
}
