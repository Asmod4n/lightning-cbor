#include "numbers.hpp"

// cbor::schema reads a number in the width of its type. Its message is the message of another type of that
// width.
TEST_CASE("cbor::schema refuses a number of another type and one that the type does not hold")
{
    const std::size_t place = ways::place_in_the_struct<std::uint8_t>;
    schema_refuses<std::int8_t>(schema_message(std::uint8_t{128}), errc::result_out_of_range, place);
    schema_refuses<std::int16_t>(schema_message(std::uint16_t{40000}), errc::result_out_of_range, place);
    schema_refuses<std::int32_t>(schema_message(greatest<std::uint32_t>), errc::result_out_of_range, place);
    schema_refuses<std::int64_t>(schema_message(greatest<std::uint64_t>), errc::result_out_of_range, place);
    schema_refuses<std::uint32_t>(schema_message(1.5F), errc::incorrect_type, place);
    schema_refuses<std::uint32_t>(schema_message(std::int32_t{-1}), errc::incorrect_type, place);
    schema_refuses<double>(schema_message(std::uint64_t{1}), errc::incorrect_type, place);
    schema_refuses<bool>(schema_message(nullptr), errc::incorrect_type, place);
    schema_refuses<std::nullptr_t>(schema_message(true), errc::incorrect_type, place);
}
