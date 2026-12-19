#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <tuple>
#include <vector>

namespace
{

template <class E> constexpr E least = std::numeric_limits<E>::lowest();
template <class E> constexpr E greatest = std::numeric_limits<E>::max();

// The compiler runs the round trip and every cut, so no read goes outside the bytes. A std::vector of a
// number type is one byte string of its elements (RFC 8746), and each cut of it must fail.
template <class E> constexpr bool a_vector_comes_back_and_every_cut_fails(const std::vector<E> &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    std::vector<E> decoded{E{1}};
    auto read = cbor::structs::decode(encoded, decoded);
    if (!read || read.offset != encoded.size() || decoded != value)
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::vector<E> cut;
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

template <class E> constexpr bool the_bounds_come_back()
{
    return a_vector_comes_back_and_every_cut_fails<E>({}) &&
           a_vector_comes_back_and_every_cut_fails<E>({least<E>, E{0}, greatest<E>, E{1}});
}

static_assert(the_bounds_come_back<std::uint8_t>());
static_assert(the_bounds_come_back<std::uint16_t>());
static_assert(the_bounds_come_back<std::uint32_t>());
static_assert(the_bounds_come_back<std::uint64_t>());
static_assert(the_bounds_come_back<std::int8_t>());
static_assert(the_bounds_come_back<std::int16_t>());
static_assert(the_bounds_come_back<std::int32_t>());
static_assert(the_bounds_come_back<std::int64_t>());
static_assert(the_bounds_come_back<float>());
static_assert(the_bounds_come_back<double>());
static_assert(the_bounds_come_back<long long>());

struct series {
    std::string name;
    std::vector<double> values;
    std::vector<std::uint16_t> counts;
    bool operator==(const series &) const = default;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

}

// A struct holds such vectors as members, and a vector longer than one block of the sink is one piece.
TEST_CASE("a std::vector of numbers comes back as a member of a struct, also when it is longer than a block")
{
    series value{"a series", {}, {1, 2, 65535}};
    const std::size_t more_than_a_block = 1000;
    for (std::size_t i = 0; i < more_than_a_block; ++i)
        value.values.push_back(static_cast<double>(i) * 0.5);
    const std::vector<std::byte> bytes = encoded(value);
    series decoded{};
    auto r = cbor::structs::decode(bytes, decoded);
    REQUIRE(r);
    CHECK(r.offset == bytes.size());
    CHECK(decoded == value);
}

// Other libraries write a list of numbers as a plain CBOR array. The same value in the data model must be
// read: each item with the rules of a single number.
TEST_CASE("a plain array of numbers is read into a std::vector of a number type")
{
    const std::vector<std::byte> plain = encoded(std::vector<std::string>{});
    std::vector<std::uint16_t> empty{7};
    auto of_the_empty = cbor::structs::decode(plain, empty);
    CHECK(of_the_empty);
    CHECK(empty.empty());

    // The library writes a std::vector of an enumeration as a plain array of the numbers, so that vector makes
    // the input that another library would send.
    enum class level : std::uint16_t { low = 1, high = 65535 };
    const std::vector<std::byte> items = encoded(std::vector<level>{level::low, level::high});
    std::vector<std::uint16_t> wide;
    auto r = cbor::structs::decode(items, wide);
    REQUIRE(r);
    CHECK(r.offset == items.size());
    CHECK(wide == std::vector<std::uint16_t>{1, 65535});

    std::vector<std::uint8_t> narrow{9};
    auto too_large = cbor::structs::decode(items, narrow);
    CHECK_FALSE(too_large);
    CHECK(too_large.ec == cbor::errc::result_out_of_range);

    std::vector<double> floats;
    auto of_another_type = cbor::structs::decode(items, floats);
    CHECK_FALSE(of_another_type);
    CHECK(of_another_type.ec == cbor::errc::incorrect_type);
}

// The plain array of another library is read item by item, so each error of an item has its own place. The
// inputs are tuples of the library: an array of three numbers, the same cut behind its head, an array whose
// second item is a text, and a text in the place of the array.
TEST_CASE("a plain array of numbers gives each error at its place")
{
    const std::vector<std::byte> three = encoded(std::tuple<std::uint16_t, std::uint16_t, std::uint16_t>{1, 2, 300});
    std::vector<std::uint16_t> read;
    auto whole = cbor::structs::decode(three, read);
    REQUIRE(whole);
    CHECK(whole.offset == three.size());
    CHECK(read == std::vector<std::uint16_t>{1, 2, 300});

    const std::size_t size_of_the_head = 1;
    std::vector<std::uint16_t> cut{5};
    auto of_the_cut = cbor::structs::decode(std::span{three}.first(size_of_the_head), cut);
    CHECK_FALSE(of_the_cut);
    CHECK(of_the_cut.ec == cbor::errc::unexpected_end);
    CHECK(of_the_cut.offset == size_of_the_head);
    CHECK(cut.empty());

    const std::vector<std::byte> with_a_text = encoded(std::tuple<std::uint16_t, std::string>{1, "a"});
    auto of_the_text = cbor::structs::decode(with_a_text, read);
    CHECK_FALSE(of_the_text);
    CHECK(of_the_text.ec == cbor::errc::incorrect_type);
    CHECK(of_the_text.offset == size_of_the_head + encoded(std::uint16_t{1}).size());

    auto of_no_array = cbor::structs::decode(encoded(std::string{"ab"}), read);
    CHECK_FALSE(of_no_array);
    CHECK(of_no_array.ec == cbor::errc::incorrect_type);
    CHECK(of_no_array.offset == 0);
}

// RFC 8746, section 2: the content of the tag of a typed array is a byte string. A text behind the tag is
// another type, and the error stands at the text. The input is a typed array of two uint16 with the head of
// its byte string changed to the head of a text of four octets.
TEST_CASE("a text behind the tag of a typed array is an incorrect type at the text")
{
    std::vector<std::byte> bytes = encoded(std::vector<std::uint16_t>{1, 2});
    const std::size_t place_of_the_bytes = encoded(std::vector<std::uint16_t>{}).size() - 1;
    bytes.at(place_of_the_bytes) = encoded(std::string{"abcd"}).front();
    std::vector<std::uint16_t> read{5};
    auto r = cbor::structs::decode(bytes, read);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_bytes);
    CHECK(read.empty());
}

// RFC 8746 has a tag for each element type and for each byte order. The typed array of another element type
// is another type, and a byte string whose length is no whole count of elements holds a broken element.
TEST_CASE("a typed array of another element type or of a broken length is an incorrect type")
{
    const std::vector<std::byte> of_uint16 = encoded(std::vector<std::uint16_t>{1, 2});
    std::vector<std::uint32_t> wider;
    auto a = cbor::structs::decode(of_uint16, wider);
    CHECK_FALSE(a);
    CHECK(a.ec == cbor::errc::incorrect_type);
    CHECK(a.offset == 0);
    std::vector<std::int16_t> of_signed;
    auto b = cbor::structs::decode(of_uint16, of_signed);
    CHECK_FALSE(b);
    CHECK(b.ec == cbor::errc::incorrect_type);

    // Three bytes behind the tag of uint16: the bytes of a typed array of three uint8, read as uint16.
    std::vector<std::byte> broken = encoded(std::vector<std::uint8_t>{1, 2, 3});
    broken.front() = of_uint16.front();
    *std::next(broken.begin()) = *std::next(of_uint16.begin());
    std::vector<std::uint16_t> value{5};
    auto c = cbor::structs::decode(broken, value);
    CHECK_FALSE(c);
    CHECK(c.ec == cbor::errc::incorrect_type);
    CHECK(c.offset == 0);
}

// The tag of the other byte order differs in one bit of the tag number (RFC 8746, section 2.1, the field e).
// The message is made from what the library wrote: that bit cleared and each element reversed.
TEST_CASE("a typed array in big endian gives the same numbers")
{
    const std::vector<std::uint32_t> value{1, 0x01020304, 4294967295};
    std::vector<std::byte> bytes = encoded(value);
    const std::size_t size_of_the_heads = bytes.size() - value.size() * sizeof(std::uint32_t);
    const std::byte bit_of_the_byte_order{0b100};
    *std::next(bytes.begin()) &= ~bit_of_the_byte_order;
    for (std::size_t at = size_of_the_heads; at < bytes.size(); at += sizeof(std::uint32_t))
        std::ranges::reverse(std::span{bytes}.subspan(at, sizeof(std::uint32_t)));
    std::vector<std::uint32_t> decoded;
    auto r = cbor::structs::decode(bytes, decoded);
    REQUIRE(r);
    CHECK(decoded == value);
}
