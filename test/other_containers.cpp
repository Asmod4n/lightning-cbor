#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <list>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{

// A container of the standard library that is no std::vector is a member of a struct as often as a vector
// is. Each one must come back as it went out, and each cut of its bytes must fail and read nothing outside.
template <class T> bool it_comes_back_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T decoded;
    auto read = cbor::structs::decode(encoded, decoded);
    if (!read || read.offset != encoded.size() || decoded != value)
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        T cut;
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

// A std::array has no allocation, so the compiler runs its round trip and every cut.
constexpr bool an_array_of_fixed_count_comes_back()
{
    const std::array<std::string, 3> value{"a", "", "a text of some length"};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    std::array<std::string, 3> decoded;
    auto read = cbor::structs::decode(encoded, decoded);
    if (!read || read.offset != encoded.size() || decoded != value)
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::array<std::string, 3> cut;
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}
static_assert(an_array_of_fixed_count_comes_back());

struct shelf {
    std::deque<std::string> queue;
    std::list<std::string> chain;
    std::array<std::string, 2> pair;
    std::set<std::string> names;
    std::unordered_set<std::int32_t> numbers;
    std::unordered_map<std::string, std::uint32_t> counts;
    bool operator==(const shelf &) const = default;
};

}

TEST_CASE("each container of the standard library comes back as it went out")
{
    CHECK(it_comes_back_and_every_cut_fails(std::deque<std::string>{"a", "", "bc"}));
    CHECK(it_comes_back_and_every_cut_fails(std::deque<std::string>{}));
    CHECK(it_comes_back_and_every_cut_fails(std::list<std::string>{"a", "", "bc"}));
    CHECK(it_comes_back_and_every_cut_fails(std::list<std::vector<std::string>>{{"a"}, {}}));
    CHECK(it_comes_back_and_every_cut_fails(std::array<std::string, 2>{"a", "bc"}));
    CHECK(it_comes_back_and_every_cut_fails(std::array<std::string, 0>{}));
    CHECK(it_comes_back_and_every_cut_fails(std::set<std::string>{"b", "a", "aa"}));
    CHECK(it_comes_back_and_every_cut_fails(std::set<std::int32_t>{-5, 0, 70000}));
    CHECK(it_comes_back_and_every_cut_fails(std::set<std::string>{}));
    // The unordered containers give their elements in an order that the hash decides, and operator== of the
    // container compares with no order.
    CHECK(it_comes_back_and_every_cut_fails(std::unordered_set<std::string>{"b", "a", "aa"}));
    CHECK(it_comes_back_and_every_cut_fails(std::unordered_map<std::string, std::uint32_t>{{"b", 2}, {"a", 1}}));
    CHECK(it_comes_back_and_every_cut_fails(
        shelf{{"q"}, {"c", "d"}, {"p", "r"}, {"n"}, {4, -4}, {{"k", 1}}}));
}

// The bytes do not say which C++ container wrote them. What a std::vector wrote is an array, and every
// container that reads an array must take it, or two programs with two container types could not talk.
TEST_CASE("an array that a vector wrote is read by each other container")
{
    const std::vector<std::string> written{"b", "a", "aa"};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, written);

    std::deque<std::string> queue{"before"};
    REQUIRE(cbor::structs::decode(encoded, queue));
    CHECK(queue == std::deque<std::string>{"b", "a", "aa"});

    std::list<std::string> chain{"before"};
    REQUIRE(cbor::structs::decode(encoded, chain));
    CHECK(chain == std::list<std::string>{"b", "a", "aa"});

    std::array<std::string, 3> fixed;
    REQUIRE(cbor::structs::decode(encoded, fixed));
    CHECK(fixed == std::array<std::string, 3>{"b", "a", "aa"});

    // Other libraries write a set as an array with no tag 258, so the read of a set takes it.
    std::set<std::string> names{"before"};
    REQUIRE(cbor::structs::decode(encoded, names));
    CHECK(names == std::set<std::string>{"a", "aa", "b"});

    // And what a set wrote, with its tag, is no array for a vector: the tag says that it is a set.
    std::vector<std::byte> of_a_set;
    cbor::structs::encode(of_a_set, std::set<std::string>{"a"});
    std::vector<std::string> not_a_set;
    auto r = cbor::structs::decode(of_a_set, not_a_set);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);
}

// A std::array says its count in its type. An array of another count is not that type, and the read must say
// so at the head and must not fill a part of the destination with a part of the input.
TEST_CASE("a std::array refuses an array of another count")
{
    std::vector<std::byte> of_three;
    cbor::structs::encode(of_three, std::vector<std::string>{"b", "a", "aa"});
    std::array<std::string, 2> two;
    auto shorter = cbor::structs::decode(of_three, two);
    CHECK(!shorter);
    CHECK(shorter.ec == cbor::errc::incorrect_type);
    CHECK(shorter.offset == 0);
    std::array<std::string, 4> four;
    auto longer = cbor::structs::decode(of_three, four);
    CHECK(!longer);
    CHECK(longer.ec == cbor::errc::incorrect_type);
    CHECK(longer.offset == 0);
}

// A set holds each element once. An array of the wire may hold one twice, and a read that dropped the second
// one without a word would hide that the peer sent something else than a set.
TEST_CASE("a set refuses an element twice and names its place")
{
    const std::vector<std::string> one{"a"};
    const std::vector<std::string> twice{"a", "a"};
    std::vector<std::byte> of_one;
    cbor::structs::encode(of_one, one);
    std::vector<std::byte> of_twice;
    cbor::structs::encode(of_twice, twice);
    std::set<std::string> names;
    auto r = cbor::structs::decode(of_twice, names);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::duplicate_key);
    CHECK(r.offset == of_one.size());
    std::unordered_set<std::string> unordered;
    auto u = cbor::structs::decode(of_twice, unordered);
    CHECK(!u);
    CHECK(u.ec == cbor::errc::duplicate_key);
    CHECK(u.offset == of_one.size());
}

// A container of one number type has one wire form, the typed array of RFC 8746, whichever C++ container
// holds the numbers. So each such container comes back, and each reads what a std::vector wrote.
TEST_CASE("a container of numbers that is no vector is a typed array too")
{
    CHECK(it_comes_back_and_every_cut_fails(std::array<double, 3>{1.5, -2.0, 0.0}));
    CHECK(it_comes_back_and_every_cut_fails(std::array<std::uint8_t, 0>{}));
    CHECK(it_comes_back_and_every_cut_fails(std::deque<std::int32_t>{-5, 0, 70000}));
    CHECK(it_comes_back_and_every_cut_fails(std::list<std::uint16_t>{1, 515}));
    CHECK(it_comes_back_and_every_cut_fails(std::deque<double>{}));

    const std::vector<std::uint16_t> written{1, 515, 65535};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, written);

    std::vector<std::byte> of_an_array;
    cbor::structs::encode(of_an_array, std::array<std::uint16_t, 3>{1, 515, 65535});
    CHECK(of_an_array == encoded);
    std::vector<std::byte> of_a_deque;
    cbor::structs::encode(of_a_deque, std::deque<std::uint16_t>{1, 515, 65535});
    CHECK(of_a_deque == encoded);
    std::vector<std::byte> of_a_list;
    cbor::structs::encode(of_a_list, std::list<std::uint16_t>{1, 515, 65535});
    CHECK(of_a_list == encoded);

    std::array<std::uint16_t, 3> fixed{};
    REQUIRE(cbor::structs::decode(encoded, fixed));
    CHECK(fixed == std::array<std::uint16_t, 3>{1, 515, 65535});
    std::deque<std::uint16_t> queue{7};
    REQUIRE(cbor::structs::decode(encoded, queue));
    CHECK(queue == std::deque<std::uint16_t>{1, 515, 65535});
    std::list<std::uint16_t> chain{7};
    REQUIRE(cbor::structs::decode(encoded, chain));
    CHECK(chain == std::list<std::uint16_t>{1, 515, 65535});

    // The typed array holds three elements, and a std::array of two is another type.
    std::array<std::uint16_t, 2> two{};
    auto r = cbor::structs::decode(encoded, two);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);
}

// The tag of the other byte order differs in one bit of the tag number (RFC 8746, section 2.1, the field e).
// The message is made from what the library wrote: that bit cleared and each element reversed. A peer on a
// big-endian machine sends this form, and each container must give the same numbers from it.
TEST_CASE("a typed array in big endian is read by each container of numbers")
{
    const std::vector<std::uint32_t> value{1, 0x01020304, 4294967295};
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    const std::size_t size_of_the_heads = bytes.size() - value.size() * sizeof(std::uint32_t);
    const std::byte bit_of_the_byte_order{0b100};
    *std::next(bytes.begin()) &= ~bit_of_the_byte_order;
    for (std::size_t at = size_of_the_heads; at < bytes.size(); at += sizeof(std::uint32_t))
        std::ranges::reverse(std::span{bytes}.subspan(at, sizeof(std::uint32_t)));

    std::array<std::uint32_t, 3> fixed{};
    REQUIRE(cbor::structs::decode(bytes, fixed));
    CHECK(fixed == std::array<std::uint32_t, 3>{1, 0x01020304, 4294967295});
    std::deque<std::uint32_t> queue;
    REQUIRE(cbor::structs::decode(bytes, queue));
    CHECK(queue == std::deque<std::uint32_t>{1, 0x01020304, 4294967295});
    std::list<std::uint32_t> chain;
    REQUIRE(cbor::structs::decode(bytes, chain));
    CHECK(chain == std::list<std::uint32_t>{1, 0x01020304, 4294967295});
}

// A function that has its elements in memory of its own writes them through a std::span, with no copy into
// a std::vector first. The bytes must be those that the vector of the same elements gives.
TEST_CASE("a std::span of elements writes what the vector of them writes")
{
    const std::vector<double> numbers{1.5, -2.0};
    std::vector<std::byte> of_the_vector;
    cbor::structs::encode(of_the_vector, numbers);
    std::vector<std::byte> of_the_span;
    cbor::structs::encode(of_the_span, std::span<const double>{numbers});
    CHECK(of_the_span == of_the_vector);

    const std::vector<std::string> texts{"a", "", "bc"};
    std::vector<std::byte> of_the_texts;
    cbor::structs::encode(of_the_texts, texts);
    std::vector<std::byte> of_the_span_of_texts;
    cbor::structs::encode(of_the_span_of_texts, std::span<const std::string>{texts});
    CHECK(of_the_span_of_texts == of_the_texts);

    // A span of std::uint8_t is a typed array of numbers, and a span of std::byte is a byte string: the two
    // items differ, because the element type says which one the user means.
    const std::vector<std::uint8_t> small{1, 2, 255};
    const std::vector<std::byte> raw{std::byte{1}, std::byte{2}, std::byte{255}};
    std::vector<std::byte> of_the_numbers;
    cbor::structs::encode(of_the_numbers, std::span<const std::uint8_t>{small});
    std::vector<std::byte> of_the_bytes;
    cbor::structs::encode(of_the_bytes, std::span<const std::byte>{raw});
    CHECK(of_the_numbers != of_the_bytes);
    std::vector<std::uint8_t> back;
    REQUIRE(cbor::structs::decode(of_the_numbers, back));
    CHECK(back == small);
}
