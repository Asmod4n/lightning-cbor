// The mpz_class of GMP is a basic integer where the value fits 64 bits, and a bignum above (RFC 8949,
// section 3.4.3). This file is a part of the build with GMP.
#include "ways.hpp"

#include <map>
#include <optional>
#include <string>

namespace
{

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way_of_structs;

struct account {
    std::string name;
    mpz_class balance;
    std::optional<mpz_class> limit;
    std::vector<mpz_class> history;
    bool operator==(const account &) const = default;
};

mpz_class power_of_two(unsigned bits)
{
    return mpz_class{1} << bits;
}
mpz_class of_128_bits(unsigned_128 number)
{
    const auto half = [](unsigned_128 part) {
        return mpz_class{std::to_string(static_cast<std::uint64_t>(part))};
    };
    return half(number >> 64) * power_of_two(64) + half(number);
}
mpz_class minus_one_minus(const mpz_class &number)
{
    return -1 - number;
}

template <class T>
concept is_written = requires(bytes &item, const T &value) { cbor::structs::encode(item, value); };
static_assert(is_written<mpz_class> && !is_written<decltype(mpz_class{} + mpz_class{})>);
static_assert(!is_written<std::map<mpz_class, std::uint32_t>>);

} // namespace

TEST_CASE("a big integer of a library comes back, with the bytes of an integer of 128 bits of the same value")
{
    const unsigned_128 one = 1;
    for (const unsigned_128 number : {one * 0, one * 5, one * 23, one * 24, (one << 64) - 1, one << 64,
                                      (one << 64) + 1, (one << 127) - 1, one << 127, ~(one * 0)}) {
        CHECK(every_way_of_structs(of_128_bits(number), 7) == encoded(number));
        if (number < one << 127)
            CHECK(every_way_of_structs(minus_one_minus(of_128_bits(number)), 7) ==
                  encoded(static_cast<signed_128>(~number)));
    }
    // Each count of bytes in the greatest limb, and a number of 2 megabytes.
    for (unsigned bits = 64; bits < 144; ++bits) {
        every_way_of_structs(mpz_class{power_of_two(bits) + bits});
        every_way_of_structs(minus_one_minus(power_of_two(bits) + bits));
    }
    ways::structs_read(encoded(mpz_class{power_of_two(16777216) + 12345}),
                       mpz_class{power_of_two(16777216) + 12345});
    const mpz_class large = power_of_two(300) + 1;
    every_way_of_structs(account{"n", large, minus_one_minus(large), {0, large, minus_one_minus(large)}});
    every_way_of_structs(account{"", 1, std::nullopt, {}}, {"before", 1, 2, {3}});
}

// Section 3.4.3: a decoder reads a bignum with leading zero bytes, and an empty byte string is the number 0.
TEST_CASE("a big integer of a library is read from each form of a bignum, and from no other item")
{
    const mpz_class number = power_of_two(128) + 9;
    for (const bool is_negative : {false, true}) {
        const auto with_the_sign = [&](const mpz_class &value) {
            return is_negative ? minus_one_minus(value) : value;
        };
        const bytes bignum = encoded(with_the_sign(number));
        const std::size_t size_of_the_two_heads = 2;
        const bytes content(bignum.begin() + size_of_the_two_heads, bignum.end());
        const auto tag = std::span{bignum}.first(1);
        for (const std::size_t zero_bytes : {1U, 3U, 6U})
            ways::structs_read(ways::joined(tag, encoded(ways::joined(bytes(zero_bytes), content))),
                               with_the_sign(number));
        ways::structs_read(ways::joined(tag, encoded(bytes{})), with_the_sign(0));
        ways::structs_refuse<mpz_class>(ways::joined(tag, encoded(std::string{"12"})), errc::incorrect_type,
                                        1, 7);
    }
    ways::structs_refuse<mpz_class>(encoded(std::string{"12"}), errc::incorrect_type, 0, 7);
    ways::structs_refuse<mpz_class>(encoded(1.5), errc::incorrect_type, 0, 7);
}
