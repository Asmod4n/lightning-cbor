#include "containers.hpp"

namespace
{

// RFC 8746, section 2: the tag of the element type, and a byte string of the elements.
template <class E> bytes typed_array(unsigned tag, const std::vector<E> &value, std::endian order)
{
    const unsigned tag_with_one_byte = (6U << 5) | 24U;
    bytes content;
    for (const E &element : value) {
        auto one = std::bit_cast<std::array<std::byte, sizeof(E)>>(element);
        if (order != std::endian::native)
            std::ranges::reverse(one);
        content = joined(content, one);
    }
    return joined(bytes{static_cast<std::byte>(tag_with_one_byte), static_cast<std::byte>(tag)},
                  encoded(content));
}

// The compiler sends the std::array of each number through every way.
template <class E, unsigned Tag, unsigned TagOfBigEndian> void a_typed_array_comes_back()
{
    using limits = std::numeric_limits<E>;
    static_assert(holds_at_compile_time(std::array<E, 2>{limits::lowest(), limits::max()}));
    const std::array<E, 4> fixed{limits::lowest(), E{0}, limits::max(), E{1}};
    const std::vector<E> value(fixed.begin(), fixed.end());
    const bytes item = typed_array(Tag, value, std::endian::little);
    CHECK(every_way_but_replace(value) == item);
    CHECK(encoded(fixed) == item);
    every_way_but_replace(std::vector<E>{});
    const bytes big = typed_array(TagOfBigEndian, value, std::endian::big);
    structs_read(big, value);
    structs_read(big, fixed);
}

} // namespace

// The tags stand in RFC 8746, section 2.1, tables 1 and 2. A uint8 has the further tag 68 of clamped
// arithmetic.
TEST_CASE("a container of numbers is a typed array of RFC 8746 with the tag of its element")
{
    a_typed_array_comes_back<std::uint8_t, 64, 68>();
    a_typed_array_comes_back<std::uint16_t, 69, 65>();
    a_typed_array_comes_back<std::uint32_t, 70, 66>();
    a_typed_array_comes_back<std::uint64_t, 71, 67>();
    a_typed_array_comes_back<std::int8_t, 72, 72>();
    a_typed_array_comes_back<std::int16_t, 77, 73>();
    a_typed_array_comes_back<std::int32_t, 78, 74>();
    a_typed_array_comes_back<std::int64_t, 79, 75>();
    a_typed_array_comes_back<float, 85, 81>();
    a_typed_array_comes_back<double, 86, 82>();
    CHECK(encoded(std::vector<long long>{7}) == encoded(std::vector<long>{7}));
    a_list_and_each_sequence(std::vector<std::uint8_t>{0, 1, 255});
    a_list_and_each_sequence(std::vector<std::uint16_t>{});
    // Longer than a block of the encoder and than a block of a std::deque.
    a_list_and_each_sequence(std::vector<std::uint16_t>(1000, 258));
    const std::vector<std::uint16_t> two{1, 515};
    CHECK(every_way(std::array<std::uint16_t, 2>{1, 515}) == encoded(two));
    CHECK(every_way(std::array<double, 2>{-0.0, 1.5}) == encoded(std::vector<double>{-0.0, 1.5}));
    const unsigned tag_of_big_endian = 65;
    const bytes big = typed_array(tag_of_big_endian, two, std::endian::big);
    structs_read(big, std::deque<std::uint16_t>{1, 515});
    structs_read(big, std::list<std::uint16_t>{1, 515});

    // A NaN keeps its bits.
    const std::vector<float> nan{
        std::bit_cast<float>(std::bit_cast<std::uint32_t>(-std::numeric_limits<float>::quiet_NaN()) | 5U)};
    const std::array<float, 1> as_an_array{nan.front()};
    std::vector<float> read;
    std::array<float, 1> read_as_an_array{};
    REQUIRE(cbor::structs::decode(encoded(nan), read));
    CHECK(encoded(read) == encoded(nan));
    REQUIRE(cbor::schema::at_path<"$.item", decltype(ways::in_a_struct(nan))>(schema_message(nan), read));
    CHECK(encoded(read) == encoded(nan));
    REQUIRE(cbor::schema::at_path<"$.item", decltype(ways::in_a_struct(as_an_array))>(
        schema_message(as_an_array), read_as_an_array));
    CHECK(encoded(read_as_an_array) == encoded(nan));
}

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
    structs_refuse<std::vector<double>>(three, errc::incorrect_type, 1, {5});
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
