#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <variant>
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
    CHECK(r.ec == cbor::errc::result_out_of_range);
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
    CHECK(above.ec == cbor::errc::result_out_of_range);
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

// A program that does not know how large a number of its peer is takes it as a cbor::bignum. A new one is
// empty, and only decode fills it: a small number and a bignum that fits fill the integer of 128 bits, so the
// program computes with it at once.
TEST_CASE("a bignum is empty until decode fills it, and holds an integer of 128 bits where the number fits")
{
    cbor::bignum number;
    CHECK(std::holds_alternative<std::monostate>(number.value()));

    const std::vector<std::byte> bytes_1 = encoded(std::uint64_t{5});
    REQUIRE(cbor::structs::decode(bytes_1, number));
    REQUIRE(std::holds_alternative<cbor::unsigned_bignum>(number.value()));
    CHECK(std::get<cbor::unsigned_bignum>(number.value()) == 5);

    const std::vector<std::byte> bytes_2 = encoded(std::int64_t{-5});
    REQUIRE(cbor::structs::decode(bytes_2, number));
    REQUIRE(std::holds_alternative<cbor::negative_bignum>(number.value()));
    CHECK(std::get<cbor::negative_bignum>(number.value()) == -5);

    const std::vector<std::byte> bytes_3 = encoded(greatest_unsigned);
    REQUIRE(cbor::structs::decode(bytes_3, number));
    CHECK(std::get<cbor::unsigned_bignum>(number.value()) == greatest_unsigned);

    const std::vector<std::byte> bytes_4 = encoded(least_signed);
    REQUIRE(cbor::structs::decode(bytes_4, number));
    CHECK(std::get<cbor::negative_bignum>(number.value()) == least_signed);

    // The value 2^127 is a tag 2 for the unsigned type; a cbor::bignum takes it as a number from 0.
    const std::vector<std::byte> bytes_5 = encoded(two_to_the_power_127);
    REQUIRE(cbor::structs::decode(bytes_5, number));
    CHECK(std::get<cbor::unsigned_bignum>(number.value()) == two_to_the_power_127);

    // After an error the destination holds what a new one holds.
    const std::vector<std::byte> bytes_6 = encoded(std::string{"12"});
    auto r = cbor::structs::decode(bytes_6, number);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 0);
    CHECK(std::holds_alternative<std::monostate>(number.value()));
}

// A number above 128 bits goes to a library of the user for larger integers. That library needs the bytes of
// the number and whether it is negative. The input is made from what the library wrote: one more byte in the
// number, and the head of the byte string counts it.
TEST_CASE("a bignum above 128 bits gives its bytes and its sign")
{
    const std::size_t size_of_the_two_heads = 2;
    for (const bool is_negative : {false, true}) {
        std::vector<std::byte> bytes = is_negative ? encoded(least_signed) : encoded(greatest_unsigned);
        const std::size_t count_of_the_number = bytes.size() - size_of_the_two_heads + 1;
        *std::next(bytes.begin()) = head_of_a_string_of<std::vector<std::byte>>(count_of_the_number);
        bytes.insert(std::next(bytes.begin(), size_of_the_two_heads), bytes.back());
        cbor::bignum number;
        auto r = cbor::structs::decode(bytes, number);
        REQUIRE(r);
        CHECK(r.offset == bytes.size());
        const cbor::bignum_content *content = std::get_if<cbor::bignum_content>(&number.value());
        REQUIRE(content != nullptr);
        CHECK(content->is_negative == is_negative);
        CHECK(content->bytes.size() == count_of_the_number);
        CHECK(std::ranges::equal(content->bytes, std::span{bytes}.subspan(size_of_the_two_heads)));
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            cbor::bignum cut;
            const std::span<const std::byte> part = std::span{bytes}.first(kept);
            auto c = cbor::structs::decode(part, cut);
            CHECK(!c);
            CHECK(c.ec == cbor::errc::unexpected_end);
        }
    }
    // Seventeen bytes whose first is zero are a number of 128 bits, and the bignum holds the integer.
    std::vector<std::byte> with_a_leading_zero = encoded(greatest_unsigned);
    *std::next(with_a_leading_zero.begin()) =
        head_of_a_string_of<std::vector<std::byte>>(with_a_leading_zero.size() - size_of_the_two_heads + 1);
    with_a_leading_zero.insert(std::next(with_a_leading_zero.begin(), size_of_the_two_heads), std::byte{});
    cbor::bignum number;
    REQUIRE(cbor::structs::decode(with_a_leading_zero, number));
    CHECK(std::get<cbor::unsigned_bignum>(number.value()) == greatest_unsigned);
}

// A bignum stands where a data item stands, and its bytes stay alive in a cbor::owning.
TEST_CASE("a bignum is a member of a struct, an element of a vector, and lives in an owning")
{
    struct account {
        std::string name;
        cbor::bignum balance;
        std::optional<cbor::bignum> limit;
    };
    struct written_account {
        std::string name;
        unsigned_128 balance;
        std::optional<signed_128> limit;
    };
    account read{};
    const std::vector<std::byte> bytes_7 = encoded(written_account{"n", two_to_the_power_64, least_signed});
    REQUIRE(cbor::structs::decode(bytes_7, read));
    CHECK(read.name == "n");
    CHECK(std::get<cbor::unsigned_bignum>(read.balance.value()) == two_to_the_power_64);
    REQUIRE(read.limit);
    CHECK(std::get<cbor::negative_bignum>(read.limit->value()) == least_signed);

    // A std::vector of integers of 128 bits is an array of items, each a basic integer or a bignum; it is no
    // typed array, because RFC 8746 has no element of 128 bits.
    const std::vector<unsigned_128> written{1, two_to_the_power_64, greatest_unsigned};
    const std::vector<std::byte> of_several = encoded(written);
    std::vector<unsigned_128> same_type;
    REQUIRE(cbor::structs::decode(of_several, same_type));
    CHECK(same_type == written);
    std::vector<cbor::bignum> several;
    REQUIRE(cbor::structs::decode(of_several, several));
    REQUIRE(several.size() == written.size());
    CHECK(std::get<cbor::unsigned_bignum>(several.back().value()) == greatest_unsigned);

    cbor::owning<cbor::bignum> kept;
    {
        std::vector<std::byte> bytes = encoded(greatest_unsigned);
        const std::size_t size_of_the_two_heads = 2;
        *std::next(bytes.begin()) = head_of_a_string_of<std::vector<std::byte>>(bytes.size() - size_of_the_two_heads + 1);
        bytes.insert(std::next(bytes.begin(), size_of_the_two_heads), bytes.back());
        REQUIRE(cbor::structs::decode(std::move(bytes), kept));
    }
    const cbor::bignum_content *content = std::get_if<cbor::bignum_content>(&kept->value());
    REQUIRE(content != nullptr);
    CHECK(content->bytes.size() == 17);
}

// RFC 8949, section 3.4.3: the byte string of a bignum can be empty, and its value is then zero. A peer can
// send this form. The input is the bignum of 2^64 with the head of an empty byte string and no content.
TEST_CASE("a bignum with an empty byte string is zero")
{
    std::vector<std::byte> bytes = encoded(two_to_the_power_64);
    const std::size_t size_of_the_two_heads = 2;
    *std::next(bytes.begin()) = head_of_a_string_of<std::vector<std::byte>>(0);
    bytes.resize(size_of_the_two_heads);
    unsigned_128 value = 7;
    auto r = cbor::structs::decode(bytes, value);
    REQUIRE(r);
    CHECK(r.offset == bytes.size());
    CHECK(value == 0);
    cbor::bignum number;
    REQUIRE(cbor::structs::decode(bytes, number));
    REQUIRE(std::holds_alternative<cbor::unsigned_bignum>(number.value()));
    CHECK(std::get<cbor::unsigned_bignum>(number.value()) == 0);
}

// A negative bignum with an n of 2^127 or more is below the least signed integer of 128 bits. The declaration
// of cbor::bignum says that it then holds the content with the sign. The input is the bignum of 2^128 - 1 with
// the tag of a negative bignum.
TEST_CASE("a negative bignum below the least integer of 128 bits gives its bytes and its sign")
{
    std::vector<std::byte> bytes = encoded(greatest_unsigned);
    bytes.front() = encoded(least_signed).front();
    cbor::bignum number;
    auto r = cbor::structs::decode(bytes, number);
    REQUIRE(r);
    CHECK(r.offset == bytes.size());
    const cbor::bignum_content *content = std::get_if<cbor::bignum_content>(&number.value());
    REQUIRE(content != nullptr);
    CHECK(content->is_negative);
    const std::size_t size_of_the_two_heads = 2;
    CHECK(std::ranges::equal(content->bytes, std::span{bytes}.subspan(size_of_the_two_heads)));
}

// A program compares two bignums that it read. Two numbers above 128 bits are equal when the sign and the bytes
// are equal, also when the bytes stand in two buffers. The same bytes with the other sign are another number.
TEST_CASE("two bignums above 128 bits compare by their sign and their bytes")
{
    const std::size_t size_of_the_two_heads = 2;
    std::vector<std::byte> positive = encoded(greatest_unsigned);
    *std::next(positive.begin()) = head_of_a_string_of<std::vector<std::byte>>(positive.size() - size_of_the_two_heads + 1);
    positive.insert(std::next(positive.begin(), size_of_the_two_heads), positive.back());
    const std::vector<std::byte> same_number = positive;
    std::vector<std::byte> negative = positive;
    negative.front() = encoded(least_signed).front();
    cbor::bignum a;
    cbor::bignum b;
    cbor::bignum c;
    REQUIRE(cbor::structs::decode(positive, a));
    REQUIRE(cbor::structs::decode(same_number, b));
    REQUIRE(cbor::structs::decode(negative, c));
    REQUIRE(std::holds_alternative<cbor::bignum_content>(a.value()));
    CHECK(a == b);
    CHECK(a != c);
}
