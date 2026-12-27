#include "edn.hpp"

#include <bit>
#include <cmath>
#include <limits>

using edn::bytes;
using edn::encoded;
using edn::is_written_as;

// Major type 1 reaches -2^64, which no integer type of 64 bits holds. Appendix A has that row.
TEST_CASE("an integer is written in decimal")
{
    is_written_as(encoded(0), "0");
    is_written_as(encoded(std::numeric_limits<std::uint64_t>::max()), "18446744073709551615");
    is_written_as(encoded(std::numeric_limits<std::int64_t>::min()), "-9223372036854775808");
}

// Section 2.2: a point or an exponent makes the number a floating-point number. With neither, a reader of the
// text would write an integer. The borders of the exponent are those of Number::toString of ECMA-262.
TEST_CASE("a floating-point number always has a point, and is the shortest text that gives it back")
{
    is_written_as(encoded(5.0), "5.0");
    is_written_as(encoded(-300.0), "-300.0");
    is_written_as(encoded(0.1), "0.1");
    is_written_as(encoded(1e-6), "0.000001");
    is_written_as(encoded(1e-7), "1.0e-07");
    is_written_as(encoded(1e20), "100000000000000000000.0");
    is_written_as(encoded(1e21), "1.0e+21");
    is_written_as(encoded(-1.5e300), "-1.5e+300");
    is_written_as(encoded(std::numeric_limits<double>::denorm_min()), "5.0e-324");
    is_written_as(encoded(std::numeric_limits<double>::max()), "1.7976931348623157e+308");
    is_written_as(encoded(std::nextafter(-1e21, 0.0)), "-999999999999999868928.0");
}

// Section 3.7: NaN stands for one NaN only. Another sign or payload is lost without float'...'.
TEST_CASE("a NaN with a sign or a payload keeps its bits")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto with_the_bit = [&](unsigned place) {
        return std::bit_cast<double>(std::bit_cast<std::uint64_t>(nan) | std::uint64_t{1} << place);
    };
    const unsigned place_of_the_sign = 63;
    const unsigned least_place_of_a_float = 29;
    is_written_as(encoded(nan), "NaN");
    is_written_as(encoded(with_the_bit(place_of_the_sign)), "float'fe00'");
    is_written_as(encoded(with_the_bit(least_place_of_a_float)), "float'7fc00001'");
    is_written_as(encoded(with_the_bit(0)), "float'7ff8000000000001'");
}

#if defined(__SIZEOF_INT128__) || defined(WITH_GMP)
namespace
{

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;

// A bignum of any content. The library writes only bignums that fit no basic integer, and a peer writes
// others.
bytes bignum_of(bool is_negative, const bytes &content)
{
    const signed_128 beyond_64_bits = static_cast<signed_128>(1) << 64;
    return ways::joined(ways::the_first(1, encoded(is_negative ? -beyond_64_bits - 1 : beyond_64_bits)),
                        encoded(content));
}

} // namespace

// Section 5.1, item 3: a decimal integer stands for the shortest item. A bignum with leading zeros, or with a
// number that a basic integer holds, keeps its bytes, so the text gives the same item back.
TEST_CASE("a bignum is written in decimal where the decimal number stands for the same item")
{
    const unsigned_128 greatest = ~unsigned_128{0};
    is_written_as(encoded(unsigned_128{1} << 64), "18446744073709551616");
    is_written_as(encoded(greatest), "340282366920938463463374607431768211455");
    is_written_as(encoded(static_cast<signed_128>(unsigned_128{1} << 127)),
                  "-170141183460469231731687303715884105728");

    const bytes seven{std::byte{7}};
    is_written_as(bignum_of(false, {}), "2(h'')");
    is_written_as(bignum_of(true, seven), "3(h'07')");
    is_written_as(bignum_of(false, ways::joined(bytes(9), seven)), "2(h'00000000000000000007')");
    is_written_as(ways::joined(ways::the_first(1, bignum_of(false, {})), encoded(std::string{"a"})),
                  "2(\"a\")");
    edn::is_refused(ways::the_first(1, bignum_of(false, {})), cbor::errc::unexpected_end, 1);

    // -2^128 has the greatest argument of 16 bytes, and 2^128 is the first number of 17 bytes.
    const bytes all_ones(16, std::byte{255});
    const bytes two_to_the_128 = ways::joined(bytes{std::byte{1}}, bytes(16));
#if defined(WITH_GMP)
    is_written_as(bignum_of(true, all_ones), "-340282366920938463463374607431768211456");
    is_written_as(bignum_of(false, two_to_the_128), "340282366920938463463374607431768211456");
    is_written_as(bignum_of(true, two_to_the_128), "-340282366920938463463374607431768211457");
    is_written_as(encoded(mpz_class{std::string(5000, '7')}), std::string(5000, '7'));
#else
    is_written_as(bignum_of(true, all_ones), "3(h'ffffffffffffffffffffffffffffffff')");
    is_written_as(bignum_of(false, two_to_the_128), "2(h'0100000000000000000000000000000000')");
#endif
}
#endif
