#include "strings.hpp"

TEST_CASE("a text and a byte string that the type does not take")
{
    const std::array<std::byte, 4> four{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    const std::array<std::byte, 5> five{};
    using fixed = std::array<std::byte, 4>;
    // The type states the count, so another count is another type.
    structs_refuse<fixed>(encoded(five), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::array<std::byte, 3>{}), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::string{"abcd"}), errc::incorrect_type, 0, four);
    // A length that claims more bytes than the input holds.
    structs_refuse<std::string>(ways::the_first(150, encoded(std::string(300, 'x'))), errc::unexpected_end,
                                150, "before");

    const std::size_t place = ways::place_in_the_struct<std::string>;
    schema_refuses<std::string>(schema_message(bytes(2)), errc::incorrect_type, place);
    schema_refuses<bytes>(schema_message(std::string{"ab"}), errc::incorrect_type, place);
    schema_refuses<fixed>(schema_message(five), errc::incorrect_type, ways::place_in_the_struct<fixed>);

    // The head of cbor::schema is longer than it must be, and each decoder takes it.
    structs_read(ways::schema_item(std::string{"text"}), std::string{"text"});
    structs_read(ways::schema_item(bytes(3)), bytes(3));
}
