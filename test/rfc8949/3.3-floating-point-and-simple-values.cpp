#include "numbers.hpp"

// RFC 8949, section 4.1: a floating-point number has the shortest encoding that preserves its value. The
// number of each pattern of half precision comes from the C library (Appendix D), not from the library under
// test.
TEST_CASE("every number of half precision is written in three bytes and read from them")
{
    const unsigned exponents = 32;
    const unsigned significands = 1024;
    const int exponent_of_a_subnormal = -24;
    const std::size_t size_of_a_half = 3;
    std::size_t wrong = 0;
    for (unsigned exponent = 0; exponent < exponents - 1; ++exponent)
        for (unsigned significand = 0; significand < significands; ++significand) {
            const unsigned one_before = exponent == 0 ? 0 : significands;
            const int shift = exponent == 0 ? 0 : static_cast<int>(exponent) - 1;
            const double number =
                std::ldexp(static_cast<double>(one_before + significand), exponent_of_a_subnormal + shift);
            for (const double value : {number, -number}) {
                const bytes item = encoded(value);
                double read = 0;
                float narrow = 0;
                const bool comes_back = ways::is_a_success(cbor::structs::decode(item, read)) &&
                                        ways::is_a_success(cbor::structs::decode(item, narrow));
                wrong += !comes_back || item.size() != size_of_a_half || !ways::are_equal(read, value) ||
                         !ways::are_equal(narrow, static_cast<float>(value)) ||
                         encoded(static_cast<float>(value)) != item;
            }
        }
    CHECK(wrong == 0);
}

TEST_CASE("a floating-point number has the shortest width that holds it, and a float refuses a loss")
{
    const double infinity = std::numeric_limits<double>::infinity();
    const double greatest_float = greatest<float>;
    const std::uint64_t quiet_nan = std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN());
    const std::uint64_t sign = std::uint64_t{1} << 63;
    // The lowest bits of the significand of a double that a half and a float hold.
    const std::uint64_t bit_of_a_half = std::uint64_t{1} << 42;
    const std::uint64_t bit_of_a_single = std::uint64_t{1} << 29;
    const std::uint64_t signalling_nan = (quiet_nan & ~(std::uint64_t{1} << 51)) | (std::uint64_t{1} << 50);
    const std::size_t half = 3;
    const std::size_t single = 5;
    const std::size_t twice = 9;
    const std::pair<double, std::size_t> rows[]{
        // 65504 is the greatest half, and 65520 is the first number that rounds to infinity in half
        // precision.
        {65504.0, half},
        {65520.0, single},
        {-0.0, half},
        {0.1, twice},
        {double{0.1F}, single},
        // 2^-24 is the least half and 2^-14 the least one that is not subnormal. 2^-149 is the least float.
        {std::ldexp(1.0, -24), half},
        {std::ldexp(1.0, -25), single},
        {std::ldexp(3.0, -25), single},
        {std::ldexp(1.0, -14), half},
        {std::ldexp(1.0, -14) + std::ldexp(1.0, -25), single},
        {std::ldexp(1.0, -126), single},
        {std::ldexp(1.0, -127), single},
        {std::ldexp(1.0, -149), single},
        {std::ldexp(1.0, -150), twice},
        {std::ldexp(3.0, -150), twice},
        {std::ldexp(1.0, -1074), twice},
        {1.0 + std::ldexp(1.0, -10), half},
        {1.0 + std::ldexp(1.0, -11), single},
        {1.0 + std::ldexp(1.0, -23), single},
        {1.0 + std::ldexp(1.0, -24), twice},
        {greatest_float, single},
        {-greatest_float, single},
        {std::nextafter(greatest_float, infinity), twice},
        {std::nextafter(-greatest_float, -infinity), twice},
        {infinity, half},
        {-infinity, half},
        {greatest<double>, twice},
        // A NaN keeps its sign and its payload, so it is short only where the bits that go are zero.
        {std::bit_cast<double>(quiet_nan), half},
        {std::bit_cast<double>(quiet_nan | sign), half},
        {std::bit_cast<double>(quiet_nan | bit_of_a_half), half},
        {std::bit_cast<double>(quiet_nan | bit_of_a_half >> 1), single},
        {std::bit_cast<double>(quiet_nan | bit_of_a_single), single},
        {std::bit_cast<double>(quiet_nan | bit_of_a_single >> 1), twice},
        {std::bit_cast<double>(quiet_nan | 1), twice},
        {std::bit_cast<double>(signalling_nan | sign), half}};
    for (const auto &[number, size] : rows) {
        CAPTURE(number);
        CHECK(every_way(number, 7).size() == size);
        structs_read(schema_item(number), number);
        if (size == twice) {
            structs_refuse<float>(encoded(number), errc::result_out_of_range, 0, 7);
            continue;
        }
        float narrow = 0;
        REQUIRE(cbor::structs::decode(encoded(number), narrow));
        CHECK(every_way(narrow, 7) == encoded(number));
        structs_read(schema_item(narrow), number);
        structs_read(schema_item(number), narrow);
    }
}

namespace
{

// Section 3.3, Table 4: 20 to 23 are false, true, null and undefined, and 24 to 31 are reserved.
constexpr bool is_unassigned(unsigned number)
{
    return number <= 19 || number >= 32;
}

// The head of major type 7. A number from 24 stands in the byte behind the initial byte.
bytes item_of_major_type_7(unsigned number)
{
    const unsigned initial = 7U << 5;
    const unsigned one_byte_follows = 24;
    if (number < one_byte_follows)
        return {static_cast<std::byte>(initial | number)};
    return {static_cast<std::byte>(initial | one_byte_follows), static_cast<std::byte>(number)};
}

} // namespace

TEST_CASE("cbor::simple_value takes the unassigned numbers of RFC 8949 Table 4 and no other one")
{
    for (unsigned number = 0; number <= greatest<std::uint8_t>; ++number) {
        CAPTURE(number);
        const auto as_a_byte = static_cast<std::uint8_t>(number);
        const bytes item = item_of_major_type_7(number);
        if (is_unassigned(number)) {
            const cbor::simple_value value{as_a_byte};
            CHECK(value.number() == number);
            CHECK(every_way_of_structs(value) == item);
        } else {
            CHECK_THROWS_AS(cbor::simple_value{as_a_byte}, std::invalid_argument);
            // The numbers from 24 to 31 in two bytes are not well-formed (section 3.3).
            structs_refuse<cbor::simple_value>(item,
                                               number < 24 ? errc::incorrect_type : errc::not_well_formed, 0);
        }
    }
}
