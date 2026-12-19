#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace
{

struct point {
    std::int16_t x;
    std::int16_t y;
    bool operator==(const point &) const = default;
};

// The same members in three forms: the containers that this file tests, their std::vector twins, and spans.
struct in_vectors {
    std::vector<std::uint16_t> sizes;
    std::vector<double> weights;
    std::vector<std::string> names;
    std::vector<point> points;
    std::vector<std::optional<std::uint8_t>> grades;
    std::uint8_t last;
    bool operator==(const in_vectors &) const = default;
};
struct in_deques_and_lists {
    std::deque<std::uint16_t> sizes;
    std::list<double> weights;
    std::deque<std::string> names;
    std::list<point> points;
    std::deque<std::optional<std::uint8_t>> grades;
    std::uint8_t last;
    bool operator==(const in_deques_and_lists &) const = default;
};
struct in_lists_and_deques {
    std::list<std::uint16_t> sizes;
    std::deque<double> weights;
    std::list<std::string> names;
    std::deque<point> points;
    std::list<std::optional<std::uint8_t>> grades;
    std::uint8_t last;
    bool operator==(const in_lists_and_deques &) const = default;
};
struct in_spans {
    std::span<const std::uint16_t> sizes;
    std::span<const double> weights;
    std::span<const std::string> names;
    std::span<const point> points;
    std::span<const std::optional<std::uint8_t>> grades;
    std::uint8_t last;
};

}
CBOR_DEFINE_TYPE(point, 2001);
CBOR_DEFINE_TYPE(in_vectors, 2002);
CBOR_DEFINE_TYPE(in_deques_and_lists, 2002);
CBOR_DEFINE_TYPE(in_lists_and_deques, 2002);
CBOR_DEFINE_TYPE(in_spans, 2002);
namespace
{

in_vectors some_vectors()
{
    return {{1, 515, 65535}, {1.5, -2.0}, {"a", "", "bcd"}, {{1, -2}, {-32768, 32767}}, {std::uint8_t{4}, std::nullopt}, 9};
}

template <class To> To with_the_elements_of(const in_vectors &from)
{
    return {{from.sizes.begin(), from.sizes.end()},
            {from.weights.begin(), from.weights.end()},
            {from.names.begin(), from.names.end()},
            {from.points.begin(), from.points.end()},
            {from.grades.begin(), from.grades.end()},
            from.last};
}

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

// An allocator that gives no memory. A container with it shows that a read asked for none.
template <class T> struct allocator_that_gives_nothing {
    using value_type = T;
    allocator_that_gives_nothing() = default;
    template <class U> allocator_that_gives_nothing(const allocator_that_gives_nothing<U> &) noexcept {}
    T *allocate(std::size_t) { throw std::bad_alloc{}; }
    void deallocate(T *, std::size_t) noexcept {}
    bool operator==(const allocator_that_gives_nothing &) const = default;
};
struct holds_a_list_that_cannot_grow {
    std::list<std::uint16_t, allocator_that_gives_nothing<std::uint16_t>> numbers;
    std::list<point, allocator_that_gives_nothing<point>> points;
    std::list<std::string, allocator_that_gives_nothing<std::string>> names;
};
struct holds_three_vectors {
    std::vector<std::uint16_t> numbers;
    std::vector<point> points;
    std::vector<std::string> names;
};

struct of_floats {
    std::vector<float> numbers;
};
struct of_doubles_in_a_deque {
    std::deque<double> numbers;
};
struct of_uint16 {
    std::uint8_t before;
    std::vector<std::uint16_t> numbers;
};
struct copied {
    std::vector<std::byte> bytes;
};
struct viewed {
    std::span<const std::byte> bytes;
};

struct tuple_behind_vectors {
    std::tuple<std::vector<point>, std::vector<std::uint16_t>, std::vector<std::string>, std::uint32_t> all;
};
struct tuple_behind_deques_and_lists {
    std::tuple<std::deque<point>, std::list<std::uint16_t>, std::list<std::string>, std::uint32_t> all;
};

}
CBOR_DEFINE_TYPE(holds_a_list_that_cannot_grow, 2003);
CBOR_DEFINE_TYPE(holds_three_vectors, 2003);
CBOR_DEFINE_TYPE(of_floats, 2005);
CBOR_DEFINE_TYPE(of_doubles_in_a_deque, 2005);
CBOR_DEFINE_TYPE(of_uint16, 2007);
CBOR_DEFINE_TYPE(copied, 2006);
CBOR_DEFINE_TYPE(viewed, 2006);
CBOR_DEFINE_TYPE(tuple_behind_vectors, 2004);
CBOR_DEFINE_TYPE(tuple_behind_deques_and_lists, 2004);

// The owner decided that the wire form does not depend on the C++ container. So a struct with a std::deque, a
// std::list or a std::span gives the bytes of the same struct with a std::vector, and each reads what the other
// wrote, in the verified and in the unverified mode. Every cut of the bytes fails, so no read goes outside them.
TEST_CASE_TEMPLATE("a deque and a list of cbor::schema give the bytes of a vector and come back", T, in_deques_and_lists,
                   in_lists_and_deques)
{
    const in_vectors as_vectors = some_vectors();
    const T value = with_the_elements_of<T>(as_vectors);
    const std::vector<std::byte> bytes = encoded(value);
    CHECK(bytes == encoded(as_vectors));

    T verified{}, unverified{};
    auto a = cbor::schema::decode(bytes, verified);
    auto b = cbor::schema::unverified_decode(bytes, unverified);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a.offset == bytes.size());
    CHECK(verified == value);
    CHECK(unverified == value);

    in_vectors from_the_other{};
    REQUIRE(cbor::schema::decode(bytes, from_the_other));
    CHECK(from_the_other == as_vectors);

    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        T cut{};
        CHECK_FALSE(cbor::schema::decode(std::span{bytes}.first(kept), cut));
        CHECK_FALSE(cbor::schema::unverified_decode(std::span{bytes}.first(kept), cut));
    }
}

// A program that holds its elements elsewhere writes them through a std::span and makes no copy of them. The
// peer reads the bytes into a std::vector.
TEST_CASE("a span of const elements of cbor::schema gives the bytes of a vector")
{
    const in_vectors as_vectors = some_vectors();
    const in_spans value{as_vectors.sizes, as_vectors.weights, as_vectors.names, as_vectors.points, as_vectors.grades,
                         as_vectors.last};
    const std::vector<std::byte> bytes = encoded(value);
    CHECK(bytes == encoded(as_vectors));
    in_vectors back{};
    REQUIRE(cbor::schema::decode(bytes, back));
    CHECK(back == as_vectors);
}

// A decode fills the destination anew: what a std::deque or a std::list held before must not stay.
TEST_CASE("a decode of cbor::schema replaces what a deque and a list held")
{
    in_deques_and_lists value = with_the_elements_of<in_deques_and_lists>(some_vectors());
    const in_vectors shorter{{7}, {}, {"z"}, {}, {std::nullopt}, 1};
    REQUIRE(cbor::schema::decode(encoded(shorter), value));
    CHECK(value == with_the_elements_of<in_deques_and_lists>(shorter));
}

// An index of a path reads the bytes and not the container, so it names an element of a std::deque and of a
// std::list as it names one of a std::vector: for a typed array, for elements of fixed size, and for elements
// behind a table of offsets. An index past the end is an error with its kind.
TEST_CASE_TEMPLATE("a path with an index reads an element of a deque and of a list", T, in_deques_and_lists, in_lists_and_deques)
{
    const std::vector<std::byte> bytes = encoded(with_the_elements_of<T>(some_vectors()));
    std::uint16_t size = 0;
    REQUIRE(cbor::schema::at_path<"$.sizes[1]", T>(bytes, size));
    CHECK(size == 515);
    REQUIRE(cbor::schema::unverified_at_path<"$.sizes[{}]", T>(bytes, size, -1));
    CHECK(size == 65535);
    std::int16_t y = 0;
    REQUIRE(cbor::schema::at_path<"$.points[{}].y", T>(bytes, y, 1));
    CHECK(y == 32767);
    std::string_view name;
    REQUIRE(cbor::schema::at_path<"$.names[2]", T>(bytes, name));
    CHECK(name == "bcd");
    std::uint8_t last = 0;
    REQUIRE(cbor::schema::at_path<"$.last", T>(bytes, last));
    CHECK(last == 9);

    auto past_the_end = cbor::schema::at_path<"$.sizes[{}]", T>(bytes, size, 3);
    CHECK_FALSE(past_the_end);
    CHECK(past_the_end.ec == cbor::errc::path_not_found);
    auto past_the_names = cbor::schema::at_path<"$.names[{}]", T>(bytes, name, 3);
    CHECK_FALSE(past_the_names);
    CHECK(past_the_names.ec == cbor::errc::path_not_found);
}

// A walk with a wildcard calls the function once for each element, in the order of the wire.
TEST_CASE_TEMPLATE("a wildcard walks the elements of a deque and of a list", T, in_deques_and_lists, in_lists_and_deques)
{
    const in_vectors as_vectors = some_vectors();
    const std::vector<std::byte> bytes = encoded(with_the_elements_of<T>(as_vectors));
    std::vector<std::int16_t> xs;
    REQUIRE(cbor::schema::at_path<"$.points[*].x", T>(bytes, [&](std::int16_t x) { xs.push_back(x); }));
    CHECK(xs == std::vector<std::int16_t>{1, -32768});
    std::vector<std::uint16_t> sizes;
    REQUIRE(cbor::schema::at_path<"$.sizes[*]", T>(bytes, [&](std::uint16_t size) { sizes.push_back(size); }));
    CHECK(sizes == as_vectors.sizes);
    std::vector<std::string> names;
    REQUIRE(cbor::schema::at_path<"$.names[*]", T>(bytes, [&](std::string_view name) { names.emplace_back(name); }));
    CHECK(names == as_vectors.names);
}

// A path into a std::tuple passes the elements before its index. Each kind of container has its own way to be
// passed: elements of fixed size, a typed array, and a table of offsets. A wrong way would read the last
// element of the tuple from another place.
TEST_CASE("a path passes a deque and a list that stand before the element it reads")
{
    const tuple_behind_vectors value{{{{1, 2}, {3, 4}}, {5, 6, 7}, {"a", "bc"}, 123456}};
    const std::vector<std::byte> bytes = encoded(value);
    CHECK(bytes == encoded(tuple_behind_deques_and_lists{{{{1, 2}, {3, 4}}, {5, 6, 7}, {"a", "bc"}, 123456}}));
    std::uint32_t last = 0;
    REQUIRE(cbor::schema::at_path<"$.all[3]", tuple_behind_deques_and_lists>(bytes, last));
    CHECK(last == 123456);
    last = 0;
    REQUIRE(cbor::schema::unverified_at_path<"$.all[3]", tuple_behind_deques_and_lists>(bytes, last));
    CHECK(last == 123456);
}

// A count in the input reserves only what the bytes left can hold. The bytes of long containers are cut short,
// so each head names more elements than the bytes hold. The lists of the destination have an allocator that
// gives nothing: a read that asked for memory before it saw the bytes would end this test with an exception.
TEST_CASE("a cut message with a large count asks a list of cbor::schema for no memory")
{
    const std::size_t many = 5000;
    const std::vector<std::vector<std::byte>> messages{
        encoded(holds_three_vectors{std::vector<std::uint16_t>(many), {}, {}}),
        encoded(holds_three_vectors{{}, std::vector<point>(many), {}}),
        encoded(holds_three_vectors{{}, {}, std::vector<std::string>(many)}),
    };
    for (const std::vector<std::byte> &whole : messages) {
        const std::size_t kept = whole.size() / 2;
        for (const bool is_verified : {true, false}) {
            holds_a_list_that_cannot_grow value{};
            const std::span<const std::byte> cut = std::span{whole}.first(kept);
            auto r = is_verified ? cbor::schema::decode(cut, value) : cbor::schema::unverified_decode(cut, value);
            CHECK_FALSE(r);
            CHECK(r.ec == cbor::errc::unexpected_end);
        }
    }
}

// A typed array states its element by its tag (RFC 8746). The verified mode refuses the bytes of another
// element type for a std::deque as it does for a std::vector.
TEST_CASE("the verified mode refuses a typed array of another element for a deque")
{
    const std::vector<std::byte> bytes = encoded(of_floats{{1.5F, 2.5F, 3.5F}});
    of_doubles_in_a_deque value{};
    auto r = cbor::schema::decode(bytes, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(value.numbers.empty());
}

// A typed array of uint16 holds two bytes for each element (RFC 8746, section 2). Three bytes hold no whole
// count of elements. decode refused them, and at_path read the first element before this test. The library
// writes no such array: tag 69 belongs to std::vector<std::uint16_t>, and a tagged_item refuses it. So the test
// takes the bytes of two elements, which stand last behind their count of four bytes in big endian
// (RFC 8949, section 3), and makes the count and the content one byte shorter, as another encoder can.
TEST_CASE("the verified mode refuses a typed array whose bytes hold no whole count of elements")
{
    std::vector<std::byte> bytes = encoded(of_uint16{7, {1, 2}});
    constexpr std::size_t bytes_of_two_elements = sizeof(std::uint16_t) * 2;
    const std::size_t last_byte_of_the_count = bytes.size() - bytes_of_two_elements - 1;
    REQUIRE(bytes[last_byte_of_the_count] == std::byte{bytes_of_two_elements});
    bytes[last_byte_of_the_count] = std::byte{bytes_of_two_elements - 1};
    bytes.pop_back();
    of_uint16 value{};
    auto r = cbor::schema::decode(bytes, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    std::uint16_t first = 0;
    auto p = cbor::schema::at_path<"$.numbers[0]", of_uint16>(bytes, first);
    CHECK_FALSE(p);
    CHECK(p.ec == cbor::errc::incorrect_type);
}

// A std::span of bytes stays the byte string that it was before the other spans came.
TEST_CASE("a span of bytes of cbor::schema is still a byte string")
{
    const std::vector<std::byte> content{std::byte{1}, std::byte{2}, std::byte{255}};
    const std::vector<std::byte> message = encoded(copied{content});
    CHECK(encoded(viewed{content}) == message);
    viewed back{};
    REQUIRE(cbor::schema::decode(message, back));
    CHECK(std::ranges::equal(back.bytes, content));
}
