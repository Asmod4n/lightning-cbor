#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace
{

struct wide {
    std::uint64_t small;
    std::int64_t negative;
    double whole;
    float single;
    std::uint16_t two;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

template <class T> bool the_value_comes_back(const T &value)
{
    T read{};
    auto r = cbor::structs::decode(encoded(value), read);
    return r && r.offset == encoded(value).size() && std::bit_cast<std::uint64_t>(static_cast<double>(read)) ==
                                                         std::bit_cast<std::uint64_t>(static_cast<double>(value));
}

}
CBOR_DEFINE_TYPE(wide, 3701);
namespace
{

constexpr std::size_t size_of_a_half = 3;
constexpr std::size_t size_of_a_single = 5;
constexpr std::size_t size_of_a_double = 9;

// The number of a pattern of half precision, worked out with the C library and not with the library under test
// (RFC 8949, Appendix D): a subnormal, a normal number or an infinity.
double number_of_the_half(unsigned sign, unsigned exponent, unsigned significand)
{
    constexpr unsigned greatest_exponent = 31;
    constexpr unsigned one_before_the_significand = 1024;
    constexpr int exponent_of_a_subnormal = -24;
    constexpr int bias_and_significand_bits = 25;
    double number = 0;
    if (exponent == 0)
        number = std::ldexp(static_cast<double>(significand), exponent_of_a_subnormal);
    else if (exponent != greatest_exponent)
        number = std::ldexp(static_cast<double>(one_before_the_significand + significand),
                            static_cast<int>(exponent) - bias_and_significand_bits);
    else
        number = std::numeric_limits<double>::infinity();
    return sign != 0 ? -number : number;
}

}

// RFC 8949 section 3: an integer is written with the shortest argument. The size is checked at each place where
// the count of following bytes changes, and each value comes back.
TEST_CASE("an integer is written with the shortest argument")
{
    const std::pair<std::uint64_t, std::size_t> sizes[]{{0, 1},          {23, 1},         {24, 2},         {255, 2},
                                                       {256, 3},        {65535, 3},      {65536, 5},      {4294967295, 5},
                                                       {4294967296, 9}, {std::numeric_limits<std::uint64_t>::max(), 9}};
    for (const auto &[value, size] : sizes) {
        CAPTURE(value);
        CHECK(encoded(value).size() == size);
        CHECK(the_value_comes_back(value));
        if (std::in_range<std::int64_t>(value)) {
            // The negative number -1 - value has the same argument, so the same size.
            const std::int64_t negative = -1 - static_cast<std::int64_t>(value);
            CHECK(encoded(negative).size() == size);
            std::int64_t read = 0;
            REQUIRE(cbor::structs::decode(encoded(negative), read));
            CHECK(read == negative);
            CHECK(encoded(static_cast<std::int64_t>(value)).size() == size);
        }
    }
    CHECK(encoded(std::uint8_t{200}).size() == 2);
    CHECK(encoded(std::uint32_t{5}) == encoded(std::uint64_t{5}));
    CHECK(encoded(std::int8_t{-5}) == encoded(std::int64_t{-5}));
    CHECK(encoded(std::numeric_limits<std::int64_t>::min()).size() == 9);
}

// RFC 8949 section 4.1: a floating-point number is written in the shortest encoding that preserves its value.
// Every number of half precision is written in three bytes and comes back, from a double and from a float.
TEST_CASE("every number of half precision is written in three bytes")
{
    constexpr unsigned exponents = 32;
    constexpr unsigned significands = 1024;
    constexpr unsigned greatest_exponent = 31;
    std::size_t wrong = 0;
    for (unsigned sign = 0; sign < 2; ++sign)
        for (unsigned exponent = 0; exponent < exponents; ++exponent)
            for (unsigned significand = 0; significand < significands; ++significand) {
                if (exponent == greatest_exponent && significand != 0)
                    continue;
                const double number = number_of_the_half(sign, exponent, significand);
                if (encoded(number).size() != size_of_a_half || !the_value_comes_back(number) ||
                    encoded(static_cast<float>(number)) != encoded(number))
                    ++wrong;
            }
    CHECK(wrong == 0);
}

// A number of single precision takes five bytes at most, exactly when a float holds it; the cast of the
// processor is the check, not the narrowing of the library. The sample has each exponent of a float with no bit,
// one bit and every bit of the significand, and the doubles beside them.
TEST_CASE("a number is written in five bytes at most exactly when a float holds it")
{
    constexpr std::uint32_t exponents = 256;
    constexpr unsigned bits_of_the_significand = 23;
    constexpr std::uint32_t every_bit = (std::uint32_t{1} << bits_of_the_significand) - 1;
    std::size_t wrong = 0;
    for (std::uint32_t sign = 0; sign < 2; ++sign)
        for (std::uint32_t exponent = 0; exponent + 1 < exponents; ++exponent)
            for (const std::uint32_t significand : {std::uint32_t{0}, std::uint32_t{1}, every_bit, std::uint32_t{1} << 22,
                                                    std::uint32_t{1} << 13, std::uint32_t{1} << 12}) {
                const auto single = std::bit_cast<float>((sign << 31) | (exponent << bits_of_the_significand) | significand);
                const double same = single;
                if (encoded(same).size() > size_of_a_single || encoded(single) != encoded(same) || !the_value_comes_back(single))
                    ++wrong;
                // The next double above it has a bit that no float holds.
                const double beside = std::nextafter(same, std::numeric_limits<double>::infinity());
                if (encoded(beside).size() != size_of_a_double || !the_value_comes_back(beside))
                    ++wrong;
            }
    CHECK(wrong == 0);
}

// Numbers just outside a shorter format keep the longer one, so no value is rounded.
TEST_CASE("a number just outside a shorter format keeps the longer format")
{
    // 65520 is the first number that rounds to infinity in half precision, and 2^-25 is half of its least number.
    CHECK(encoded(65520.0).size() == size_of_a_single);
    CHECK(encoded(std::ldexp(1.0, -25)).size() == size_of_a_single);
    CHECK(encoded(65504.0).size() == size_of_a_half);
    CHECK(encoded(std::ldexp(1.0, -24)).size() == size_of_a_half);
    // 2^-150 is half of the least float, and the next double above the greatest float fits no float.
    CHECK(encoded(std::ldexp(1.0, -150)).size() == size_of_a_double);
    CHECK(encoded(std::ldexp(1.0, -149)).size() == size_of_a_single);
    CHECK(encoded(std::nextafter(static_cast<double>(std::numeric_limits<float>::max()),
                                 std::numeric_limits<double>::infinity())).size() == size_of_a_double);
    CHECK(encoded(0.1).size() == size_of_a_double);
    CHECK(encoded(0.1F).size() == size_of_a_single);
    CHECK(encoded(-0.0).size() == size_of_a_half);
    CHECK(the_value_comes_back(-0.0));
    CHECK(the_value_comes_back(std::numeric_limits<double>::denorm_min()));
}

// A NaN gets a shorter encoding only where the bits that the shorter significand drops are zero, so its sign
// and its payload come back (section 4.1).
TEST_CASE("a NaN keeps its sign and its payload in the shortest width that holds them")
{
    constexpr std::uint64_t quiet_nan = 0x7ff8000000000000;
    constexpr std::uint64_t signalling_nan = 0x7ff4000000000000;
    constexpr std::uint64_t sign = std::uint64_t{1} << 63;
    constexpr unsigned first_bit_that_a_half_holds = 42;
    constexpr unsigned first_bit_that_a_single_holds = 29;
    const std::pair<std::uint64_t, std::size_t> sizes[]{
        {quiet_nan, size_of_a_half},
        {quiet_nan | sign, size_of_a_half},
        {quiet_nan | (std::uint64_t{1} << first_bit_that_a_half_holds), size_of_a_half},
        {quiet_nan | (std::uint64_t{1} << (first_bit_that_a_half_holds - 1)), size_of_a_single},
        {quiet_nan | (std::uint64_t{1} << first_bit_that_a_single_holds), size_of_a_single},
        {quiet_nan | (std::uint64_t{1} << (first_bit_that_a_single_holds - 1)), size_of_a_double},
        {quiet_nan | 1, size_of_a_double},
        {signalling_nan | sign, size_of_a_half}};
    for (const auto &[bits, size] : sizes) {
        CAPTURE(bits);
        const std::vector<std::byte> item = encoded(std::bit_cast<double>(bits));
        CHECK(item.size() == size);
        double read = 0;
        REQUIRE(cbor::structs::decode(item, read));
        CHECK(std::bit_cast<std::uint64_t>(read) == bits);
    }
}

// The read takes every width, also the ones that the library does not write any more. cbor::schema writes each
// number in the width of its type, so its bytes are the source: each member of its array is read through a path.
TEST_CASE("a number in a longer form than the shortest is read")
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, wide{5, -5, 2.0, 1.5F, 7});
    std::uint64_t small = 0;
    REQUIRE(cbor::structs::at_path<"$[0]">(bytes, small));
    CHECK(small == 5);
    std::uint8_t into_a_byte = 0;
    REQUIRE(cbor::structs::at_path<"$[0]">(bytes, into_a_byte));
    CHECK(into_a_byte == 5);
    std::int8_t negative = 0;
    REQUIRE(cbor::structs::at_path<"$[1]">(bytes, negative));
    CHECK(negative == -5);
    double whole = 0;
    REQUIRE(cbor::structs::at_path<"$[2]">(bytes, whole));
    CHECK(whole == 2.0);
    float narrow = 0;
    REQUIRE(cbor::structs::at_path<"$[2]">(bytes, narrow));
    CHECK(narrow == 2.0F);
    REQUIRE(cbor::structs::at_path<"$[3]">(bytes, whole));
    CHECK(whole == 1.5);
    std::uint64_t two = 0;
    REQUIRE(cbor::structs::at_path<"$[4]">(bytes, two));
    CHECK(two == 7);
    // The same members are shorter in the form of cbor::structs.
    CHECK(encoded(std::uint64_t{5}).size() + encoded(std::int64_t{-5}).size() + encoded(2.0).size() + encoded(1.5F).size() +
              encoded(std::uint16_t{7}).size() < bytes.size());
}
