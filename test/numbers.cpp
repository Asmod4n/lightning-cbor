// Integers, floating-point numbers, simple values, enumerations and bignums. A row is a value and the size or
// the bytes that RFC 8949 gives for it, or an item and the error of the type that cannot hold it.
#include "ways.hpp"

#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace
{

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::schema_item;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;

template <class T> constexpr T least = std::numeric_limits<T>::lowest();
template <class T> constexpr T greatest = std::numeric_limits<T>::max();

// The compiler runs every way for the bounds of each type, so none has an overflow or a read outside of the
// bytes.
template <class... Ts>
constexpr bool the_bounds_hold_at_compile_time =
    ((holds_at_compile_time(least<Ts>) && holds_at_compile_time(Ts{0}) &&
      holds_at_compile_time(greatest<Ts>)) &&
     ...);
static_assert(the_bounds_hold_at_compile_time<std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t>);
static_assert(the_bounds_hold_at_compile_time<std::int8_t, std::int16_t, std::int32_t, std::int64_t>);
static_assert(the_bounds_hold_at_compile_time<float, double>);
static_assert(holds_at_compile_time(true) && holds_at_compile_time(nullptr) &&
              holds_at_compile_time(cbor::undefined));

// The number goes into each type that holds it, with the size that its argument has. Each other type refuses
// it.
template <class T, class N> void one_type(N number, std::size_t size)
{
    if (std::in_range<T>(number)) {
        CHECK(every_way(static_cast<T>(number), T{7}).size() == size);
        structs_read(schema_item(number), static_cast<T>(number));
    } else {
        const bool has_another_sign = std::unsigned_integral<T> && std::cmp_less(number, 0);
        const errc code = has_another_sign ? errc::incorrect_type : errc::result_out_of_range;
        structs_refuse<T>(encoded(number), code, 0, 7);
        structs_refuse<T>(schema_item(number), code, 0, 7);
    }
}
template <class N> void each_type(N number, std::size_t size)
{
    one_type<std::uint8_t>(number, size), one_type<std::uint16_t>(number, size),
        one_type<std::uint32_t>(number, size);
    one_type<std::uint64_t>(number, size), one_type<std::int8_t>(number, size),
        one_type<std::int16_t>(number, size);
    one_type<std::int32_t>(number, size), one_type<std::int64_t>(number, size);
}

} // namespace

// RFC 8949, section 3: the argument of a head takes 0, 1, 2, 4 or 8 bytes behind the initial byte. The rows
// stand on the two sides of each border of an argument and of each C++ type.
TEST_CASE("an integer has the shortest argument, and a type that does not hold it refuses it")
{
    const std::pair<std::uint64_t, std::size_t> rows[]{{0, 1},
                                                       {23, 1},
                                                       {24, 2},
                                                       {127, 2},
                                                       {128, 2},
                                                       {255, 2},
                                                       {256, 3},
                                                       {32767, 3},
                                                       {32768, 3},
                                                       {65535, 3},
                                                       {65536, 5},
                                                       {2147483647, 5},
                                                       {2147483648, 5},
                                                       {4294967295, 5},
                                                       {4294967296, 9},
                                                       {greatest<std::int64_t>, 9},
                                                       {greatest<std::uint64_t>, 9}};
    for (const auto &[number, size] : rows) {
        CAPTURE(number);
        each_type(number, size);
        // The number -1 - n has the argument n (section 3.1, major type 1).
        if (std::in_range<std::int64_t>(number))
            each_type(-1 - static_cast<std::int64_t>(number), size);
    }
}

// cbor::schema reads a number in the width of its type. Its message is the message of another type of that
// width.
TEST_CASE("cbor::schema refuses a number of another type and one that the type does not hold")
{
    const std::size_t place = ways::place_in_the_struct<std::uint8_t>;
    schema_refuses<std::int8_t>(schema_message(std::uint8_t{128}), errc::result_out_of_range, place);
    schema_refuses<std::int16_t>(schema_message(std::uint16_t{40000}), errc::result_out_of_range, place);
    schema_refuses<std::int32_t>(schema_message(greatest<std::uint32_t>), errc::result_out_of_range, place);
    schema_refuses<std::int64_t>(schema_message(greatest<std::uint64_t>), errc::result_out_of_range, place);
    schema_refuses<std::uint32_t>(schema_message(1.5F), errc::incorrect_type, place);
    schema_refuses<std::uint32_t>(schema_message(std::int32_t{-1}), errc::incorrect_type, place);
    schema_refuses<double>(schema_message(std::uint64_t{1}), errc::incorrect_type, place);
    schema_refuses<bool>(schema_message(nullptr), errc::incorrect_type, place);
    schema_refuses<std::nullptr_t>(schema_message(true), errc::incorrect_type, place);
}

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

namespace
{

enum class small : std::uint8_t { zero, last = 255 };
enum class wide : std::int64_t { least = std::numeric_limits<std::int64_t>::min(), minus = -1 };
enum unscoped : std::int16_t { low = -300 };

} // namespace

// The declarations say that an enumeration is the item of its underlying type and takes every value of that
// type.
TEST_CASE("an enumeration is the number of its underlying type")
{
    CHECK(every_way(small::last) == encoded(std::uint8_t{255}));
    CHECK(every_way(static_cast<small>(7)) == encoded(std::uint8_t{7}));
    CHECK(every_way(wide::least) == encoded(least<std::int64_t>));
    CHECK(every_way(wide::minus) == encoded(std::int8_t{-1}));
    CHECK(every_way(low) == encoded(std::int16_t{-300}));
    structs_refuse<small>(encoded(std::uint16_t{256}), errc::result_out_of_range, 0, small::last);
    structs_refuse<small>(encoded(std::string{"one"}), errc::incorrect_type, 0, small::last);
}

#if defined(__SIZEOF_INT128__)
namespace
{

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;
constexpr unsigned_128 two_to_the_64 = static_cast<unsigned_128>(1) << 64;
constexpr unsigned_128 two_to_the_127 = static_cast<unsigned_128>(1) << 127;
constexpr unsigned_128 greatest_unsigned = ~static_cast<unsigned_128>(0);
constexpr signed_128 least_signed = static_cast<signed_128>(two_to_the_127);

static_assert(holds_at_compile_time(greatest_unsigned) && holds_at_compile_time(two_to_the_64 - 1));
static_assert(holds_at_compile_time(least_signed) && holds_at_compile_time(~least_signed));

// RFC 8949, section 3.4.3: tag 2 or 3 and a byte string that holds the number in network byte order. The
// initial byte of the tag comes from a bignum that the library wrote.
bytes bignum_item(bool is_negative, const bytes &content)
{
    return ways::joined(
        ways::the_first(1, encoded(is_negative ? least_signed : static_cast<signed_128>(two_to_the_64))),
        encoded(content));
}

// The value of the bignum, or the reason why there is none, for one item and for each cut of it.
void a_bignum_reads(const bytes &item, const auto &expected)
{
    cbor::bignum number;
    const auto r = cbor::structs::decode(item, number);
    CHECK(r);
    CHECK(r.offset == item.size());
    using held = std::remove_cvref_t<decltype(expected)>;
    REQUIRE(std::holds_alternative<held>(number.value()));
    CHECK((std::get<held>(number.value()) == expected));
    for (std::size_t count = 0; count < item.size(); ++count) {
        const bytes cut = ways::the_first(count, item);
        const auto refused = cbor::structs::decode(cut, number);
        CHECK(refused.ec == errc::unexpected_end);
        CHECK(std::holds_alternative<std::monostate>(number.value()));
    }
}

struct ledger {
    unsigned_128 total;
    std::optional<signed_128> change;
    bool operator==(const ledger &) const = default;
};

} // namespace

TEST_CASE("an integer of 128 bits is a basic integer where it fits 64 bits, and a bignum above")
{
    CHECK(every_way_of_structs(static_cast<unsigned_128>(5)) == encoded(std::uint8_t{5}));
    CHECK(every_way_of_structs(two_to_the_64 - 1) == encoded(greatest<std::uint64_t>));
    CHECK(every_way_of_structs(static_cast<signed_128>(-5)) == encoded(std::int8_t{-5}));
    CHECK(every_way_of_structs(-static_cast<signed_128>(two_to_the_64)).size() == 9);
    const bytes all_ones(16, std::byte{255});
    CHECK(every_way_of_structs(greatest_unsigned) == bignum_item(false, all_ones));
    bytes the_first_bit_is_zero = all_ones;
    the_first_bit_is_zero.front() >>= 1;
    CHECK(every_way_of_structs(least_signed) == bignum_item(true, the_first_bit_is_zero));
    CHECK(every_way_of_structs(~least_signed) == bignum_item(false, the_first_bit_is_zero));
    every_way_of_structs(ledger{greatest_unsigned, least_signed});
    every_way_of_structs(ledger{two_to_the_64, std::nullopt});
    // It is an array of items, because RFC 8746 has no element of 128 bits.
    CHECK(every_way_of_structs(std::vector<unsigned_128>{1, two_to_the_64}) ==
          encoded(std::tuple<std::uint8_t, unsigned_128>{1, two_to_the_64}));

    // Section 3.4.3: a decoder must take leading zeros, and an empty byte string is zero.
    bytes with_a_zero = ways::joined(bytes{std::byte{0}}, all_ones);
    structs_read(bignum_item(false, with_a_zero), greatest_unsigned);
    structs_read(bignum_item(false, {}), unsigned_128{0});
    const bytes above_128_bits(17, std::byte{255});
    structs_refuse<unsigned_128>(bignum_item(false, above_128_bits), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(bignum_item(false, all_ones), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(bignum_item(true, all_ones), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(encoded(two_to_the_127), errc::result_out_of_range, 0, 7);
    structs_refuse<unsigned_128>(bignum_item(true, all_ones), errc::incorrect_type, 0, 7);
    structs_refuse<unsigned_128>(encoded(std::int8_t{-5}), errc::incorrect_type, 0, 7);
    // The content of the tag must be a byte string.
    const bytes text_behind_the_tag =
        ways::joined(ways::the_first(1, encoded(two_to_the_64)), encoded(std::string{"12"}));
    structs_refuse<unsigned_128>(text_behind_the_tag, errc::incorrect_type, 1, 7);
}

TEST_CASE(
    "a cbor::bignum holds an integer of 128 bits where the number fits, and the bytes and the sign above")
{
    using cbor::negative_bignum, cbor::unsigned_bignum;
    a_bignum_reads(encoded(std::uint8_t{5}), unsigned_bignum{5});
    a_bignum_reads(encoded(std::int8_t{-5}), negative_bignum{-5});
    a_bignum_reads(encoded(greatest_unsigned), unsigned_bignum{greatest_unsigned});
    a_bignum_reads(encoded(least_signed), negative_bignum{least_signed});
    a_bignum_reads(encoded(two_to_the_127), unsigned_bignum{two_to_the_127});
    a_bignum_reads(bignum_item(false, {}), unsigned_bignum{0});
    const bytes all_ones(16, std::byte{255});
    a_bignum_reads(bignum_item(false, ways::joined(bytes{std::byte{0}}, all_ones)),
                   unsigned_bignum{greatest_unsigned});

    // The declaration says that a number that fits neither type gives its bytes and its sign.
    const auto its_bytes = [](const cbor::bignum &number) {
        REQUIRE(std::holds_alternative<cbor::bignum_content>(number.value()));
        const cbor::bignum_content content = std::get<cbor::bignum_content>(number.value());
        return std::pair{content.is_negative, bytes(content.bytes.begin(), content.bytes.end())};
    };
    bytes above_128_bits(17, std::byte{255});
    above_128_bits.back() = std::byte{7};
    cbor::bignum a, b, c, d;
    const bytes positive = bignum_item(false, above_128_bits);
    const bytes positive_again = positive;
    const bytes negative = bignum_item(true, above_128_bits);
    const bytes below_the_least = bignum_item(true, all_ones);
    REQUIRE(cbor::structs::decode(positive, a));
    REQUIRE(cbor::structs::decode(positive_again, b));
    REQUIRE(cbor::structs::decode(negative, c));
    REQUIRE(cbor::structs::decode(below_the_least, d));
    CHECK((its_bytes(a) == std::pair{false, above_128_bits}));
    CHECK((its_bytes(c) == std::pair{true, above_128_bits}));
    CHECK((its_bytes(d) == std::pair{true, all_ones}));
    CHECK(a == b);
    CHECK(a != c);

    // It stands where a data item stands, and an owning keeps its bytes alive.
    std::vector<cbor::bignum> several;
    const bytes of_two = encoded(std::vector<unsigned_128>{1, greatest_unsigned});
    REQUIRE(cbor::structs::decode(of_two, several));
    CHECK((std::get<unsigned_bignum>(several.back().value()) == greatest_unsigned));
    cbor::owning<cbor::bignum> kept;
    REQUIRE(cbor::structs::decode(bytes(positive), kept));
    CHECK((its_bytes(*kept) == std::pair{false, above_128_bits}));
}
#endif
