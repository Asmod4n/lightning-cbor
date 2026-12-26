// The containers of the standard library: typed arrays of numbers (RFC 8746), arrays, sets and maps. The
// bytes do not say which container wrote them, so each container of a row gives the bytes of the std::vector
// and reads them.
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <version>
#if defined(__cpp_lib_flat_map)
#include <flat_map>
#endif

namespace
{

struct point {
    std::int16_t x;
    std::int16_t y;
    bool operator==(const point &) const = default;
};
struct named {
    std::string name;
    std::uint32_t number;
    bool operator==(const named &) const = default;
};
// Large in memory and short on the wire.
struct record {
    std::uint64_t id = 0;
    std::optional<std::array<std::uint64_t, 64>> spare;
    bool operator==(const record &) const = default;
};
struct three_texts {
    std::string first, second, third;
    bool operator==(const three_texts &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(point, 2101);
CBOR_DEFINE_TYPE(named, 2102);
CBOR_DEFINE_TYPE(record, 2103);
CBOR_DEFINE_TYPE(three_texts, 2104);
namespace
{

using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using texts = std::vector<std::string>;

// The value and the bytes of the same elements in each container. The library reads a std::list where it
// reads a std::deque, so only some rows send a std::list through every way.
template <class E> void each_sequence(const std::vector<E> &value)
{
    const bytes item = every_way_but_replace(value);
    const bytes message = schema_message(value);
    const std::deque<E> deque(value.begin(), value.end());
    CHECK(every_way_but_replace(deque, std::deque<E>(3)) == item);
    CHECK(encoded(std::span<const E>{value}) == item);
    CHECK(schema_message(deque) == message);
    CHECK(schema_message(std::span<const E>{value}) == message);
}

template <class E> void a_list_and_each_sequence(const std::vector<E> &value)
{
    each_sequence(value);
    const std::list<E> list(value.begin(), value.end());
    CHECK(every_way_but_replace(list, std::list<E>(3)) == encoded(value));
    CHECK(schema_message(list) == schema_message(value));
}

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

TEST_CASE("a container of other items is an array of them")
{
    static_assert(holds_at_compile_time(std::array<std::string, 1>{"a"}));
    const bytes of_texts = encoded(std::tuple<std::string, std::string, std::string>{"b", "", "aa"});
    CHECK(encoded(texts{"b", "", "aa"}) == of_texts);
    CHECK(every_way_but_replace(std::array<std::string, 3>{"b", "", "aa"}) == of_texts);
    CHECK(encoded(std::vector<point>{{1, 2}}) == encoded(std::tuple<point>{{1, 2}}));
    a_list_and_each_sequence(texts{"b", "", "aa"});
    a_list_and_each_sequence(texts{});
    each_sequence(std::vector<point>{{1, -2}, {-32768, 32767}});
    each_sequence(std::vector<named>{{"a", 1}, {"", 70000}});
    each_sequence(std::vector<std::optional<std::uint8_t>>{4, std::nullopt});
    each_sequence(std::vector<std::array<std::byte, 4>>{{std::byte{1}}, {std::byte{255}}});
    // More than one block of a std::deque.
    each_sequence(std::vector<point>(300, point{1, 2}));
    every_way(std::array<point, 2>{{{1, 2}, {3, 4}}});
    every_way(std::array<std::array<float, 2>, 2>{{{1.5F, -2.5F}, {0.0F, 4.0F}}});
    every_way_but_replace(std::array<std::string, 0>{});
    every_way_but_replace(std::vector<texts>{{"a", "bc"}, {}, {"a text of some length"}});
    every_way_but_replace(std::vector<std::vector<std::uint16_t>>{{1, 2}, {}, {65535}});
    every_way_but_replace(std::vector<std::array<point, 1>>{{{{1, 2}}}, {{{3, 4}}}});

    structs_refuse<std::array<std::string, 2>>(of_texts, errc::incorrect_type, 0);
    structs_refuse<std::array<std::string, 4>>(of_texts, errc::incorrect_type, 0);
    structs_refuse<std::vector<texts>>(encoded(std::tuple<texts, std::tuple<int>>{{"a"}, {200}}),
                                       errc::incorrect_type, 5, {{"before"}});
    using keys = std::vector<std::array<std::byte, 4>>;
    structs_refuse<keys>(encoded(std::tuple<std::array<std::byte, 4>, std::array<std::byte, 5>>{}),
                         errc::incorrect_type, 6, keys(1));
    structs_refuse<std::vector<point>>(encoded(std::vector<named>{{"a", 1}}), errc::incorrect_type, 1,
                                       {{1, 2}});
}

// The registry of CBOR tags gives tag 258 to a set. A set reads an array with that tag or with no tag.
TEST_CASE("a set is an array with tag 258 and holds each element once")
{
    using set = std::set<std::string>;
    using unordered = std::unordered_set<std::string>;
    using numbers = std::set<std::uint16_t>;
    const std::size_t size_of_the_tag = 3;
    const bytes item = every_way_but_replace(set{"b", "a", "aa"}, {"before"});
    CHECK(bytes(item.begin() + size_of_the_tag, item.end()) == encoded(texts{"a", "aa", "b"}));
    const bytes tag = ways::the_first(size_of_the_tag, item);
    CHECK(static_cast<unsigned>(tag[1]) * 256 + static_cast<unsigned>(tag[2]) == 258);
    every_way_but_replace(unordered{"b", "a", "aa"}, {"before"});
    every_way_but_replace(set{});
    every_way_but_replace(numbers{1, 515, 65535}, {7});
    every_way_but_replace(std::set<std::pair<std::int32_t, std::string>>{{1, "one"}, {1, "uno"}, {2, "two"}});
    structs_read(encoded(texts{"b", "a"}), set{"a", "b"});
    structs_read(encoded(texts{"b", "a"}), unordered{"a", "b"});

    structs_refuse<set>(encoded(texts{"a", "a"}), errc::duplicate_key, 3, {"before"});
    structs_refuse<unordered>(encoded(texts{"a", "a"}), errc::duplicate_key, 3, {"before"});
    structs_refuse<set>(encoded(cbor::tagged_item<texts, 3700>{{"a"}}), errc::incorrect_type, 0);
    structs_refuse<set>(joined(tag, encoded(std::map<int, int>{{1, 2}})), errc::incorrect_type,
                        size_of_the_tag);
    structs_refuse<texts>(item, errc::incorrect_type, 0);

    // In cbor::schema a set of numbers is its tag, a count and the numbers; a set of texts is a pair of a
    // table with its count and of the texts with their count.
    const std::size_t place = ways::place_in_the_struct<set> + size_of_the_tag;
    const bytes one_number = ways::schema_item(std::uint16_t{1});
    schema_refuses<numbers>(changed(schema_message(numbers{1, 2}), place + 5 + one_number.size(), one_number),
                            errc::duplicate_key, place + 5 + one_number.size(), errc::duplicate_key);
    const std::size_t place_of_the_texts = place + 1 + 5 + 2 * 5 + 5;
    const bytes a = ways::schema_item(std::string{"a"});
    schema_refuses<set>(changed(schema_message(set{"a", "b"}), place_of_the_texts + a.size(), a),
                        errc::duplicate_key, place_of_the_texts + a.size(), errc::duplicate_key);
}

namespace
{

template <class M> void a_map_comes_back(const M &value)
{
    every_way_but_replace(value);
    every_way_but_replace(M{});
}

} // namespace

TEST_CASE("a map holds each key once")
{
    using dictionary = std::map<std::string, std::uint16_t>;
    using numbers = std::map<std::uint16_t, std::uint16_t>;
    a_map_comes_back(dictionary{{"", 7}, {"a", 1}, {"longer key", 65535}});
    a_map_comes_back(numbers{{1, 10}, {65535, 20}});
    a_map_comes_back(
        std::map<std::int64_t, std::string>{{-70000, "a"}, {-1, "b"}, {0, "c"}, {24, "e"}, {65536, "f"}});
    a_map_comes_back(std::map<std::uint16_t, point>{{1, {2, -3}}, {65535, {0, 0}}});
    a_map_comes_back(std::map<std::string, named>{{"a", {"x", 1}}, {"", {"", 2}}});
    a_map_comes_back(std::unordered_map<std::uint32_t, std::string>{{7, "seven"}, {70000, ""}});
#if defined(__cpp_lib_flat_map)
    a_map_comes_back(std::flat_map<std::int8_t, std::uint8_t>{{std::int8_t{-1}, std::uint8_t{1}},
                                                              {std::int8_t{2}, std::uint8_t{0}}});
#endif
    every_way_of_structs(std::map<std::optional<std::string>, std::uint8_t>{{std::nullopt, 1}, {"a", 2}});

    // The second pair becomes the first one. A pair of `dictionary` has three bytes here, behind a head of
    // one byte.
    const bytes two = encoded(dictionary{{"a", 1}, {"b", 2}});
    const std::size_t size_of_a_pair = 3;
    const bytes pair(two.begin() + 1, two.begin() + 1 + size_of_a_pair);
    structs_refuse<dictionary>(changed(two, 1 + size_of_a_pair, pair), errc::duplicate_key,
                               1 + size_of_a_pair, {{"before", 1}});
    structs_refuse<std::unordered_map<std::string, std::uint16_t>>(
        changed(two, 1 + size_of_a_pair, pair), errc::duplicate_key, 1 + size_of_a_pair, {{"before", 1}});
    structs_refuse<dictionary>(encoded(std::map<std::string, std::string>{{"a", "b"}}), errc::incorrect_type,
                               3);

    // In cbor::schema a map of numbers is a count and the pairs; a map with texts is a pair of a table with
    // its count and of the map with its count.
    const std::size_t place = ways::place_in_the_struct<numbers> + 5;
    const bytes one = ways::schema_item(std::uint16_t{1});
    schema_refuses<numbers>(changed(schema_message(numbers{{1, 1}, {2, 1}}), place + 2 * one.size(), one),
                            errc::duplicate_key, place + 2 * one.size(), errc::duplicate_key);
    schema_refuses<numbers>(
        changed(schema_message(numbers{{1, 1}, {2, 1}}), place, ways::schema_item(std::int16_t{-1})),
        errc::incorrect_type, place);
    const std::size_t place_of_the_texts = ways::place_in_the_struct<dictionary> + 1 + 5 + 2 * 5 + 5;
    const bytes a = ways::schema_item(std::string{"a"});
    const std::size_t size_in_the_schema = a.size() + one.size();
    schema_refuses<dictionary>(
        changed(schema_message(dictionary{{"a", 1}, {"b", 1}}), place_of_the_texts + size_in_the_schema, a),
        errc::duplicate_key, place_of_the_texts + size_in_the_schema, errc::duplicate_key);
}

namespace
{

// The table of a container of dynamic elements: the head of a pair, the count, an entry of five bytes for
// each element, a tag if the container has one, and the count again before the elements. `value` has three
// elements, and the first one of `shorter` is one byte shorter, so the entries behind it have other offsets.
template <class T>
void a_wrong_table_is_refused(const T &value, const T &shorter, std::size_t size_of_a_tag = 0)
{
    const bytes message = schema_message(value);
    const bytes of_the_shorter = schema_message(shorter);
    const bytes of_true = encoded(true);
    const std::size_t place = ways::place_in_the_struct<T>;
    const std::size_t place_of_the_second_entry = place + 1 + 5 + 5;
    const std::size_t place_of_the_second_count = place + 1 + 5 + 3 * 5 + size_of_a_tag;
    const auto entry = std::span{of_the_shorter}.subspan(place_of_the_second_entry, 5);
    schema_refuses<T>(changed(message, place, of_true), errc::incorrect_type, place);
    schema_refuses<T>(changed(message, place + 1, of_true), errc::incorrect_type, place + 1);
    schema_refuses<T>(changed(message, place_of_the_second_entry, bytes(entry.begin(), entry.end())),
                      errc::incorrect_type, place_of_the_second_entry, errc::incorrect_type);
    schema_refuses<T>(changed(message, place_of_the_second_entry, of_true), errc::incorrect_type,
                      place_of_the_second_entry);
    schema_refuses<T>(changed(message, place_of_the_second_count + 4, of_true), errc::incorrect_type,
                      place_of_the_second_count);
}

} // namespace

TEST_CASE("cbor::schema refuses a table of offsets that is wrong")
{
    a_wrong_table_is_refused<texts>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::deque<std::string>>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::array<std::string, 3>>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::map<std::string, std::uint16_t>>({{"aa", 1}, {"b", 2}, {"c", 3}},
                                                                   {{"a", 1}, {"b", 2}, {"c", 3}});
    a_wrong_table_is_refused<std::set<std::string>>({"aa", "b", "c"}, {"a", "b", "c"}, 3);

    // The type of a std::array states the count, so the unverified read refuses another one too.
    using three = std::array<std::string, 3>;
    using two = std::array<std::string, 2>;
    const std::size_t place = ways::place_in_the_struct<two>;
    schema_refuses<two>(schema_message(three{"a", "b", "c"}), errc::incorrect_type, place,
                        errc::incorrect_type);
    schema_refuses<std::array<point, 2>>(schema_message(std::array<point, 3>{}), errc::incorrect_type, 6);
}

namespace
{

// An allocator that refuses a block of more bytes than the limit. A count in the input must reserve only what
// the bytes left can hold, so a short input asks for no large block.
template <class T, std::size_t Limit> struct allocator_with_a_limit {
    using value_type = T;
    template <class U> struct rebind {
        using other = allocator_with_a_limit<U, Limit>;
    };
    allocator_with_a_limit() = default;
    template <class U> allocator_with_a_limit(const allocator_with_a_limit<U, Limit> &) noexcept {}
    T *allocate(std::size_t count)
    {
        if (count > Limit / sizeof(T))
            throw std::bad_alloc{};
        return std::allocator<T>{}.allocate(count);
    }
    void deallocate(T *memory, std::size_t count) noexcept { std::allocator<T>{}.deallocate(memory, count); }
    template <class U> bool operator==(const allocator_with_a_limit<U, Limit> &) const noexcept
    {
        return true;
    }
};
template <class T> using limited_vector = std::vector<T, allocator_with_a_limit<T, 65536>>;
template <class T> using list_with_no_memory = std::list<T, allocator_with_a_limit<T, 0>>;

template <class T> void the_first_half_reserves_nothing(const std::vector<T> &value)
{
    const bytes item = encoded(value);
    const bytes message = schema_message(value);
    const bytes half_of_the_message = ways::the_first(message.size() / 2, message);
    const bytes half_of_the_item = ways::the_first(item.size() / 2, item);
    limited_vector<T> vector;
    CHECK(cbor::structs::decode(half_of_the_item, vector).ec == errc::unexpected_end);
    // Only the table of offsets and the typed array show that the bytes end before the first element is read.
    ways::holds_before_a_text<list_with_no_memory<T>> list{};
    CHECK(cbor::schema::decode(half_of_the_message, list).ec == errc::unexpected_end);
    CHECK(cbor::schema::unverified_decode(half_of_the_message, list).ec == errc::unexpected_end);
}

} // namespace

TEST_CASE("a count that claims more elements than the bytes hold reserves no memory")
{
    the_first_half_reserves_nothing(std::vector<std::uint16_t>(5000));
    the_first_half_reserves_nothing(std::vector<point>(5000));
    the_first_half_reserves_nothing(texts(5000));
    // Ten thousand items of one byte are too short for as many records, and the first one is no record.
    const std::size_t count = 10000;
    const bytes claim = encoded(texts(count));
    limited_vector<record> records;
    const auto r = cbor::structs::decode(claim, records);
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.offset == claim.size() - count);
    // In cbor::schema the least item of three_texts is longer than an empty text.
    const bytes message = schema_message(texts(count));
    ways::holds_before_a_text<limited_vector<three_texts>> list{};
    CHECK(cbor::schema::decode(message, list).ec == errc::unexpected_end);
    CHECK(cbor::schema::unverified_decode(message, list).ec == errc::unexpected_end);
    // A map and an array that claim 70000 items, behind the key of a map that is passed or before three of
    // the items.
    std::map<std::string, std::uint8_t> pairs;
    for (std::size_t i = 0; i < 70000; ++i)
        pairs.emplace(std::to_string(i), std::uint8_t{1});
    structs_refuse<std::map<std::string, std::uint8_t>>(ways::the_first(15, encoded(pairs)),
                                                        errc::unexpected_end, 15, {{"before", 1}});
    structs_refuse<texts>(ways::the_first(11, encoded(texts(70000, "a"))), errc::unexpected_end, 11,
                          {"before"});
}

// The count check takes the least size of an item, so a list of the shortest items must pass it.
TEST_CASE("a container of the shortest items of its type comes back")
{
    const std::size_t count = 700;
    using namespace std::chrono;
    every_way_but_replace(std::vector<record>(count));
    every_way_but_replace(std::vector<std::optional<record>>(count));
    every_way_but_replace(std::vector<three_texts>(count));
    every_way_but_replace(std::vector<sys_seconds>(count));
    every_way_but_replace(std::vector<sys_time<nanoseconds>>(count));
    every_way_but_replace(std::vector<seconds>(count));
    every_way_but_replace(std::vector<year_month_day>(count, sys_days{}));
    every_way_but_replace(std::map<std::uint64_t, record>{{0, {}}, {1, {}}});
}
