// A second CBOR library reads what this library wrote. nlohmann/json is a plain decoder: it knows nothing of
// the types of this library, so what it gives back is what any decoder gets.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <string_view>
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

nlohmann::json read_by_the_other_library(const std::vector<std::uint8_t> &encoded)
{
    return nlohmann::json::from_cbor(encoded);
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
