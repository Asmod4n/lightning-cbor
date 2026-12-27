#include "pets.hpp"

TEST_CASE("cbor::schema refuses an index that the variant does not have, and another head")
{
    using three = std::variant<std::string, std::uint32_t, std::uint16_t>;
    using two = std::variant<std::string, std::uint32_t>;
    const std::size_t place = ways::place_in_the_struct<two>;
    const std::size_t place_of_the_index = place + 1;
    every_way_but_replace(two{std::uint32_t{70000}}, "before");
    every_way_but_replace(two{"a text"}, std::uint32_t{1});
    schema_refuses<two>(schema_message(three{std::uint16_t{5}}), errc::result_out_of_range,
                        place_of_the_index, errc::result_out_of_range);
    const bytes message = schema_message(two{std::uint32_t{5}});
    schema_refuses<two>(ways::changed(message, place, encoded(true)), errc::incorrect_type, place);
    schema_refuses<two>(ways::changed(message, place_of_the_index, encoded(true)), errc::incorrect_type,
                        place);
}

// A variant holds no value after an exception in emplace: here a std::deque longer than its max_size throws.
// libstdc++ keeps the old value where the new alternative is a std::string or a std::vector, so the
// alternative is a std::deque.
TEST_CASE("encode throws for a variant that holds no value and leaves the destination as it was")
{
    using texts = std::deque<std::string>;
    using either = std::variant<std::uint8_t, texts>;
    ways::holds_before_a_text<either> holder{1, std::uint8_t{1}, "text", 3};
    CHECK_THROWS_AS(holder.item.emplace<1>(texts{}.max_size() + 1), std::length_error);
    REQUIRE(holder.item.valueless_by_exception());
    const bytes before = encoded(std::string{"before"});
    bytes grown = before;
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, holder.item), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, holder), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(grown, holder), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(fixed, holder.item), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, holder), std::invalid_argument);
    CHECK(grown == before);
}
