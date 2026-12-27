#include "structs_of_schema.hpp"

TEST_CASE("a struct with a large array of bytes comes back, and a wrong byte of its heads is refused")
{
    // The read compares the layout in words. An expression over every word of this struct is deeper than the
    // limit of a compiler.
    const auto value = std::make_unique<with_a_large_array>();
    value->id = 7;
    value->data.front() = std::byte{1};
    value->data.back() = std::byte{2};
    value->end = 9;
    const bytes message = ways::encoded_by_schema(*value);
    const auto read = std::make_unique<with_a_large_array>();
    CHECK(cbor::schema::decode(message, *read));
    CHECK(*read == *value);
    const std::size_t size_of_the_last_member = 1 + sizeof(value->end);
    const std::size_t place_of_the_last_head = message.size() - size_of_the_last_member;
    const auto refused =
        cbor::schema::decode(ways::changed(message, place_of_the_last_head, ways::encoded(false)), *read);
    CHECK(refused.ec == errc::incorrect_type);
    CHECK(refused.offset == place_of_the_last_head);
}

// 65537 views of one text of 65536 bytes are more than 2^32 bytes on the wire and take one megabyte of
// memory.
TEST_CASE("encode throws for an item of more bytes than a uint32 counts, and leaves the vector as it was")
{
    const std::string one(65536, 'x');
    const auto value = ways::in_a_struct(std::vector<std::string_view>(65537, std::string_view{one}));
    const bytes before = ways::encoded(std::string{"before"});
    bytes grown = before;
    CHECK_THROWS_AS(cbor::schema::encode(grown, value), std::length_error);
    CHECK(grown == before);
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, value), std::length_error);
}
