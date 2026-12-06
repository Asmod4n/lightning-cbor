#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;

constexpr unsigned_128 two_to_the_power_64 = static_cast<unsigned_128>(1) << 64;
constexpr unsigned_128 two_to_the_power_127 = static_cast<unsigned_128>(1) << 127;
constexpr unsigned_128 greatest_unsigned = ~static_cast<unsigned_128>(0);
constexpr signed_128 least_signed = static_cast<signed_128>(two_to_the_power_127);
constexpr signed_128 greatest_signed = ~least_signed;

template <class T> constexpr std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The compiler runs the round trip and every cut of the bytes, so no read of a bignum goes outside its bytes.
// The read loads 16 bytes in one piece where they are there, and near the end of the input it must not.
template <class T> constexpr bool it_comes_back_and_every_cut_fails(T value)
{
    const std::vector<std::byte> bytes = encoded(value);
    T back{};
    auto read = cbor::structs::decode(bytes, back);
    if (!read || read.offset != bytes.size() || back != value)
        return false;
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        T cut{};
        auto r = cbor::structs::decode(std::span{bytes}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

static_assert(it_comes_back_and_every_cut_fails<unsigned_128>(0));
static_assert(it_comes_back_and_every_cut_fails<unsigned_128>(two_to_the_power_64 - 1));
static_assert(it_comes_back_and_every_cut_fails<unsigned_128>(two_to_the_power_64));
static_assert(it_comes_back_and_every_cut_fails<unsigned_128>(greatest_unsigned));
static_assert(it_comes_back_and_every_cut_fails<signed_128>(-1));
static_assert(it_comes_back_and_every_cut_fails<signed_128>(-static_cast<signed_128>(two_to_the_power_64)));
static_assert(it_comes_back_and_every_cut_fails<signed_128>(-static_cast<signed_128>(two_to_the_power_64) - 1));
static_assert(it_comes_back_and_every_cut_fails<signed_128>(least_signed));
static_assert(it_comes_back_and_every_cut_fails<signed_128>(greatest_signed));

struct ledger {
    unsigned_128 total;
    std::optional<signed_128> change;
    std::string name;
    bool operator==(const ledger &) const = default;
};

// The head of a string of `count` bytes, taken from what the library writes for such a string.
template <class Text> std::byte head_of_a_string_of(std::size_t count)
{
    return encoded(Text(count, typename Text::value_type{})).front();
}

}

// RFC 8949 Appendix A holds two bignums: the first number above the unsigned 64 bits and the first below the
// negative 64 bits. They are the official examples, so the read gives their values and the write gives their bytes.
TEST_CASE("the two bignums of RFC 8949 Appendix A are read and written")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        if (row.diagnostic == "18446744073709551616") {
            ++rows;
            unsigned_128 value = 0;
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK(r);
            CHECK(value == two_to_the_power_64);
            CHECK(encoded(value) == row.encoded);
            signed_128 with_a_sign = 0;
            CHECK(cbor::structs::decode(row.encoded, with_a_sign));
            CHECK(with_a_sign == static_cast<signed_128>(two_to_the_power_64));
        }
        if (row.diagnostic == "-18446744073709551617") {
            ++rows;
            signed_128 value = 0;
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK(r);
            CHECK(value == -static_cast<signed_128>(two_to_the_power_64) - 1);
            CHECK(encoded(value) == row.encoded);
        }
    }
    // A parser of the table that finds neither row would let this test pass with nothing checked.
    CHECK(rows == 2);
}

// The preferred serialization writes a value that fits 64 bits as a basic integer, also when the C++ type has
// 128 bits. So a peer with a 64-bit field and a peer with a 128-bit field read each other for such values.
TEST_CASE("a value of 128 bits that fits 64 bits is a basic integer")
{
    CHECK(encoded(static_cast<unsigned_128>(5)) == encoded(std::uint64_t{5}));
    CHECK(encoded(two_to_the_power_64 - 1) == encoded(~std::uint64_t{0}));
    CHECK(encoded(static_cast<signed_128>(-5)) == encoded(std::int64_t{-5}));
    unsigned_128 wide = 0;
    REQUIRE(cbor::structs::decode(encoded(std::uint64_t{70000}), wide));
    CHECK(wide == 70000);
    signed_128 wide_with_a_sign = 0;
    REQUIRE(cbor::structs::decode(encoded(std::int64_t{-70000}), wide_with_a_sign));
    CHECK(wide_with_a_sign == -70000);
}

// RFC 8949 section 3.4.3: a decoder MUST read a bignum that has leading zeroes. The input is made from what the
// library wrote: one zero byte goes in before the number, and the head of the byte string counts one byte more.
TEST_CASE("a bignum with leading zero bytes is read, and one that is too large is refused")
{
    for (const unsigned_128 value : {two_to_the_power_64, greatest_unsigned}) {
        std::vector<std::byte> bytes = encoded(value);
        const std::size_t size_of_the_two_heads = 2;
        const std::size_t count_of_the_content = bytes.size() - size_of_the_two_heads;
        *std::next(bytes.begin()) = head_of_a_string_of<std::vector<std::byte>>(count_of_the_content + 1);
        bytes.insert(std::next(bytes.begin(), size_of_the_two_heads), std::byte{});
        unsigned_128 read = 0;
        auto r = cbor::structs::decode(bytes, read);
        CHECK(r);
        CHECK(read == value);
        CHECK(r.offset == bytes.size());
    }
    // Seventeen bytes whose first is not zero are a number above 128 bits.
    std::vector<std::byte> too_large = encoded(greatest_unsigned);
    const std::size_t size_of_the_two_heads = 2;
    *std::next(too_large.begin()) = head_of_a_string_of<std::vector<std::byte>>(too_large.size() - size_of_the_two_heads + 1);
    too_large.insert(std::next(too_large.begin(), size_of_the_two_heads), too_large.back());
    unsigned_128 refused = 0;
    auto r = cbor::structs::decode(too_large, refused);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::value_out_of_range);
    CHECK(r.offset == 0);
}

// A value that the destination cannot hold must be an error with its kind, not another number.
TEST_CASE("an integer of 128 bits refuses what it cannot hold")
{
    unsigned_128 no_sign = 7;
    auto negative = cbor::structs::decode(encoded(static_cast<signed_128>(-5)), no_sign);
    CHECK(!negative);
    CHECK(negative.ec == cbor::errc::incorrect_type);
    auto negative_bignum = cbor::structs::decode(encoded(least_signed), no_sign);
    CHECK(!negative_bignum);
    CHECK(negative_bignum.ec == cbor::errc::incorrect_type);

    signed_128 with_a_sign = 7;
    auto above = cbor::structs::decode(encoded(two_to_the_power_127), with_a_sign);
    CHECK(!above);
    CHECK(above.ec == cbor::errc::value_out_of_range);
    CHECK(above.offset == 0);

    // A text behind tag 2 is no bignum: the content of the tag must be a byte string.
    std::vector<std::byte> text_behind_the_tag = encoded(two_to_the_power_64);
    const std::size_t size_of_the_two_heads = 2;
    *std::next(text_behind_the_tag.begin()) = head_of_a_string_of<std::string>(text_behind_the_tag.size() - size_of_the_two_heads);
    auto text = cbor::structs::decode(text_behind_the_tag, no_sign);
    CHECK(!text);
    CHECK(text.ec == cbor::errc::incorrect_type);
    CHECK(text.offset == 1);

    auto no_number = cbor::structs::decode(encoded(std::string{"12"}), no_sign);
    CHECK(!no_number);
    CHECK(no_number.ec == cbor::errc::incorrect_type);
}

// A user writes such a number as a member of a struct, also as one that may be absent.
TEST_CASE("an integer of 128 bits is a member of a struct and the content of an optional")
{
    const ledger value{greatest_unsigned, least_signed, "n"};
    ledger back{};
    REQUIRE(cbor::structs::decode(encoded(value), back));
    CHECK(back == value);
    const ledger with_no_change{two_to_the_power_64, std::nullopt, ""};
    REQUIRE(cbor::structs::decode(encoded(with_no_change), back));
    CHECK(back == with_no_change);
}
