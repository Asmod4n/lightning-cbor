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

constexpr unsigned bits_of_64 = 64;
constexpr unsigned bits_of_128 = 128;
constexpr std::size_t size_of_the_two_heads = 2;

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The head of a string of `count` bytes, taken from what the library writes for such a string.
template <class Text> std::byte head_of_a_string_of(std::size_t count)
{
    return encoded(Text(count, typename Text::value_type{})).front();
}

// The tests are written for a type T, so that another library for big integers runs them as they are.
template <class T> struct maker;
template <> struct maker<mpz_class> {
    // The decimal text holds every value of 64 bits, also where unsigned long has 32 bits.
    static mpz_class of(std::uint64_t number) { return mpz_class{std::to_string(number)}; }
    static mpz_class two_to_the_power(unsigned bits) { return mpz_class{1} << bits; }
};

template <class T> T of_128_bits(unsigned_128 number)
{
    return maker<T>::of(static_cast<std::uint64_t>(number >> bits_of_64)) * maker<T>::two_to_the_power(bits_of_64) +
           maker<T>::of(static_cast<std::uint64_t>(number));
}

template <class T> T minus_one_minus(const T &number)
{
    return T{maker<T>::of(0) - number - maker<T>::of(1)};
}

template <class T> void it_comes_back(const T &value)
{
    const std::vector<std::byte> bytes = encoded(value);
    T back = maker<T>::of(7);
    auto r = cbor::structs::decode(bytes, back);
    REQUIRE(r);
    CHECK(r.offset == bytes.size());
    CHECK(back == value);
}

template <class T> void every_cut_fails(const T &value)
{
    const std::vector<std::byte> bytes = encoded(value);
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        T cut;
        auto r = cbor::structs::decode(std::span{bytes}.first(kept), cut);
        CHECK(!r);
        CHECK(r.ec == cbor::errc::unexpected_end);
    }
}

template <class T> struct account {
    std::string name;
    T balance;
    std::optional<T> limit;
    std::vector<T> history;
    bool operator==(const account &) const = default;
};

#define BIG_INTEGERS mpz_class

}

// A user of GMP holds numbers of any size. The library must give back each number it wrote: at the
// bounds of 64 and 128 bits, where the form on the wire changes, at every count of bytes from 9 to 18, so that
// the top limb of the other library holds each count of bytes once, and with both signs.
TEST_CASE_TEMPLATE("a big integer of a library comes back, and every cut of its bytes fails", T, BIG_INTEGERS)
{
    const T two_to_the_power_64 = maker<T>::two_to_the_power(bits_of_64);
    const T two_to_the_power_128 = maker<T>::two_to_the_power(bits_of_128);
    const T one = maker<T>::of(1);
    for (const T &number : {maker<T>::of(0), one, maker<T>::of(23), maker<T>::of(24), T{two_to_the_power_64 - one},
                            two_to_the_power_64, T{two_to_the_power_64 + one}, T{two_to_the_power_128 - one},
                            two_to_the_power_128, T{two_to_the_power_128 + one}}) {
        it_comes_back(number);
        every_cut_fails(number);
        it_comes_back(minus_one_minus(number));
        every_cut_fails(minus_one_minus(number));
    }
    const unsigned bits_of_18_bytes = 144;
    for (unsigned bits = bits_of_64; bits < bits_of_18_bytes; ++bits) {
        const T number = maker<T>::two_to_the_power(bits) + maker<T>::of(bits);
        it_comes_back(number);
        it_comes_back(minus_one_minus(number));
    }
}

// The owner asked for numbers up to 2 megabytes. One such number shows that no length of the wire is held in a
// narrow type on the way.
TEST_CASE_TEMPLATE("a big integer of 2 megabytes comes back", T, BIG_INTEGERS)
{
    const unsigned bits_of_2_megabytes = 2U * 1024U * 1024U * 8U;
    const T number = maker<T>::two_to_the_power(bits_of_2_megabytes) + maker<T>::of(12345);
    it_comes_back(number);
    it_comes_back(minus_one_minus(number));
    CHECK(encoded(number).size() > bits_of_2_megabytes / 8);
}

// A peer that holds the same number in an integer of 128 bits, or in one of 64 bits, must read what a user of
// GMP wrote, and the other way. So the bytes are the same for the same value: a basic integer where the
// value fits 64 bits, and a bignum with no leading zero byte above (RFC 8949, sections 3.4.3 and 4.1).
TEST_CASE_TEMPLATE("a big integer of a library is written as an integer of 128 bits of the same value is", T, BIG_INTEGERS)
{
    const unsigned_128 two_to_the_power_64 = static_cast<unsigned_128>(1) << bits_of_64;
    const unsigned_128 two_to_the_power_127 = static_cast<unsigned_128>(1) << (bits_of_128 - 1);
    for (const unsigned_128 number : {static_cast<unsigned_128>(0), static_cast<unsigned_128>(5), two_to_the_power_64 - 1,
                                      two_to_the_power_64, two_to_the_power_64 + 1, two_to_the_power_127 - 1,
                                      two_to_the_power_127, ~static_cast<unsigned_128>(0)}) {
        CHECK(encoded(of_128_bits<T>(number)) == encoded(number));
        T from_128;
        REQUIRE(cbor::structs::decode(encoded(number), from_128));
        CHECK(from_128 == of_128_bits<T>(number));
        if (number < two_to_the_power_127) {
            const auto negative = static_cast<signed_128>(~number);
            CHECK(encoded(minus_one_minus(of_128_bits<T>(number))) == encoded(negative));
            REQUIRE(cbor::structs::decode(encoded(negative), from_128));
            CHECK(from_128 == minus_one_minus(of_128_bits<T>(number)));
        }
    }
    CHECK(encoded(maker<T>::of(5)) == encoded(std::uint64_t{5}));
    CHECK(encoded(minus_one_minus(maker<T>::of(4))) == encoded(std::int64_t{-5}));
}

// RFC 8949 section 3.4.3: a decoder MUST read a bignum that has leading zeroes, and an empty byte string is the
// number 0, so tag 3 on it is -1. The input is made from what the library wrote: zero bytes go in before the
// number, and the head of the byte string counts them.
TEST_CASE_TEMPLATE("a big integer of a library is read from a bignum with leading zero bytes and from an empty one", T,
                   BIG_INTEGERS)
{
    const T number = maker<T>::two_to_the_power(bits_of_128) + maker<T>::of(9);
    for (const T &value : {number, minus_one_minus(number)}) {
        for (const std::size_t zero_bytes : {1U, 3U, 6U}) {
            std::vector<std::byte> bytes = encoded(value);
            const std::size_t count_of_the_content = bytes.size() - size_of_the_two_heads;
            *std::next(bytes.begin()) = head_of_a_string_of<std::vector<std::byte>>(count_of_the_content + zero_bytes);
            bytes.insert(std::next(bytes.begin(), size_of_the_two_heads), zero_bytes, std::byte{});
            T read;
            auto r = cbor::structs::decode(bytes, read);
            REQUIRE(r);
            CHECK(r.offset == bytes.size());
            CHECK(read == value);
        }
    }
    for (const bool is_negative : {false, true}) {
        const std::vector<std::byte> bignum = encoded(is_negative ? minus_one_minus(number) : number);
        const std::vector<std::byte> empty{bignum.front(), head_of_a_string_of<std::vector<std::byte>>(0)};
        T read = maker<T>::of(7);
        REQUIRE(cbor::structs::decode(empty, read));
        CHECK(read == (is_negative ? minus_one_minus(maker<T>::of(0)) : maker<T>::of(0)));
    }
}

// An item that is no integer must be an error with its kind and its place, not a number.
TEST_CASE_TEMPLATE("a big integer of a library refuses what is no integer", T, BIG_INTEGERS)
{
    T number;
    auto text = cbor::structs::decode(encoded(std::string{"12"}), number);
    CHECK(!text);
    CHECK(text.ec == cbor::errc::incorrect_type);
    CHECK(text.offset == 0);

    auto floating = cbor::structs::decode(encoded(1.5), number);
    CHECK(!floating);
    CHECK(floating.ec == cbor::errc::incorrect_type);

    // A text behind tag 2 is no bignum: the content of the tag must be a byte string.
    std::vector<std::byte> text_behind_the_tag = encoded(maker<T>::two_to_the_power(bits_of_128));
    *std::next(text_behind_the_tag.begin()) = head_of_a_string_of<std::string>(text_behind_the_tag.size() - size_of_the_two_heads);
    auto r = cbor::structs::decode(text_behind_the_tag, number);
    CHECK(!r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == 1);
}

// A user writes such a number where every other data item stands: as a member of a struct, as one that may be
// absent, and as an element of a std::vector.
TEST_CASE_TEMPLATE("a big integer of a library is a member of a struct, the content of an optional and an element", T,
                   BIG_INTEGERS)
{
    const T large = maker<T>::two_to_the_power(300) + maker<T>::of(1);
    const account<T> value{"n", large, minus_one_minus(large), {maker<T>::of(0), large, minus_one_minus(large)}};
    account<T> back{};
    REQUIRE(cbor::structs::decode(encoded(value), back));
    CHECK(back == value);
    const account<T> with_no_limit{"", maker<T>::of(1), std::nullopt, {}};
    REQUIRE(cbor::structs::decode(encoded(with_no_limit), back));
    CHECK(back == with_no_limit);
}
