#include "containers.hpp"

namespace
{

// The same wrong item for each container of uint16.
void containers_of_uint16_refuse(const bytes &item, errc code, std::size_t place,
                                 std::source_location row = std::source_location::current())
{
    structs_refuse<std::vector<std::uint16_t>>(item, code, place, {5}, row);
    structs_refuse<std::deque<std::uint16_t>>(item, code, place, {5}, row);
    structs_refuse<std::list<std::uint16_t>>(item, code, place, {5}, row);
}

} // namespace

// Other libraries write a list of numbers as a plain array, and each item has the rules of a single number.
TEST_CASE("a container of numbers reads a plain array, and refuses what is no list of its numbers")
{
    const bytes three = encoded(std::tuple<int, int, int>{1, 2, 300});
    structs_read(three, std::vector<std::uint16_t>{1, 2, 300});
    structs_read(three, std::deque<std::uint16_t>{1, 2, 300});
    structs_read(three, std::list<std::uint16_t>{1, 2, 300});
    structs_read(three, std::array<std::uint16_t, 3>{1, 2, 300});
    structs_read(encoded(std::tuple<>{}), std::vector<std::uint16_t>{});
    for (std::size_t count = 0; count < three.size(); ++count)
        containers_of_uint16_refuse(ways::the_first(count, three), errc::unexpected_end, count);
    structs_refuse<std::vector<std::uint8_t>>(three, errc::result_out_of_range, 3, {5});
    structs_read(three, std::vector<double>{1, 2, 300});
    structs_refuse<std::array<std::uint16_t, 2>>(three, errc::incorrect_type, 0, {5});
    containers_of_uint16_refuse(encoded(std::tuple<int, std::string>{1, "a"}), errc::incorrect_type, 2);
    structs_refuse<std::array<std::uint16_t, 2>>(encoded(std::tuple<int, std::string>{1, "a"}),
                                                 errc::incorrect_type, 2, {5});

    // Another tag, a text behind the tag, a length that is no whole count, and another count.
    const std::size_t size_of_the_tag = 2;
    const bytes typed = encoded(std::vector<std::uint16_t>{1, 2});
    containers_of_uint16_refuse(encoded(std::vector<std::uint32_t>{1, 2}), errc::incorrect_type, 0);
    containers_of_uint16_refuse(encoded(std::vector<std::int16_t>{1, 2}), errc::incorrect_type, 0);
    containers_of_uint16_refuse(
        changed(typed, size_of_the_tag, ways::the_first(1, encoded(std::string{"abcd"}))),
        errc::incorrect_type, size_of_the_tag);
    containers_of_uint16_refuse(joined(ways::the_first(size_of_the_tag, typed), encoded(bytes(3))),
                                errc::incorrect_type, 0);
    structs_refuse<std::array<std::uint16_t, 3>>(typed, errc::incorrect_type, 0, {5});

    // In cbor::schema the head of the byte string has five bytes behind the tag.
    using numbers = std::vector<std::uint16_t>;
    const std::size_t place = ways::place_in_the_struct<numbers>;
    const bytes message = schema_message(numbers{1, 2});
    schema_refuses<numbers>(schema_message(std::vector<std::int16_t>{1, 2}), errc::incorrect_type, place);
    schema_refuses<std::deque<double>>(schema_message(std::vector<float>{1, 2}), errc::incorrect_type, place);
    const bytes of_three_bytes = ways::the_first(5, ways::schema_item(bytes(3)));
    const bytes of_60000_numbers = ways::the_first(7, ways::schema_item(numbers(60000)));
    schema_refuses<numbers>(changed(message, place, of_60000_numbers), errc::unexpected_end, message.size(),
                            errc::unexpected_end);
    bytes broken = changed(message, place + size_of_the_tag, of_three_bytes);
    broken.erase(broken.begin() + static_cast<std::ptrdiff_t>(place + 7 + 3));
    std::uint16_t first = 7;
    using root = decltype(ways::in_a_struct(numbers{}));
    CHECK(cbor::schema::at_path<"$.item[0]", root>(broken, first).ec == errc::incorrect_type);
    CHECK(first == 0);
    numbers read{7};
    CHECK(cbor::schema::at_path<"$.item", root>(broken, read).ec == errc::incorrect_type);
    CHECK(read.empty());
}
