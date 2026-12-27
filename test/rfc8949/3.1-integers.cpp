#include "numbers.hpp"

namespace
{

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

// JSON and other encoders write a whole number as an integer (RFC 8949, section 6.2). A floating-point type
// takes it where it holds the number exactly, so no digit is lost. 2^24 and 2^53 are the first numbers behind
// which a float and a double have gaps. -2^64 is the least number of major type 1, and no integer type of 64
// bits holds it.
TEST_CASE("a floating-point type reads an integer that it holds exactly, and refuses each other integer")
{
    const std::uint64_t gap_of_a_float = std::uint64_t{1} << 24;
    const std::uint64_t gap_of_a_double = std::uint64_t{1} << 53;
    for (const std::int64_t number : {0, 5, -1, -300, 70000, 1 << 24, -(1 << 24)}) {
        CAPTURE(number);
        structs_read(encoded(number), static_cast<double>(number));
        structs_read(encoded(number), static_cast<float>(number));
        structs_read(schema_item(number), static_cast<double>(number));
    }
    structs_read(encoded(std::uint64_t{1} << 63), std::ldexp(1.0, 63));
    structs_read(encoded(std::uint64_t{1} << 63), std::ldexp(1.0F, 63));
    structs_read(encoded(least<std::int64_t>), -std::ldexp(1.0, 63));
    structs_read(encoded(gap_of_a_double + 2), std::ldexp(1.0, 53) + 2);
    // The number -1 - n is exact although n is not, and the other way round.
    structs_read(encoded(-static_cast<std::int64_t>(gap_of_a_double + 2)), -std::ldexp(1.0, 53) - 2);
    structs_read(encoded(-static_cast<std::int64_t>(gap_of_a_double * 2)), -std::ldexp(1.0, 54));

    structs_refuse<float>(encoded(gap_of_a_float + 1), errc::result_out_of_range, 0, 7);
    structs_refuse<float>(encoded(-static_cast<std::int64_t>(gap_of_a_float) - 1), errc::result_out_of_range,
                          0, 7);
    structs_refuse<double>(encoded(gap_of_a_double + 1), errc::result_out_of_range, 0, 7);
    structs_refuse<double>(encoded(-static_cast<std::int64_t>(gap_of_a_double) - 1),
                           errc::result_out_of_range, 0, 7);
    structs_refuse<double>(encoded(greatest<std::uint64_t>), errc::result_out_of_range, 0, 7);
    structs_refuse<double>(encoded(std::string{"5"}), errc::incorrect_type, 0, 7);
    structs_refuse<double>(encoded(true), errc::incorrect_type, 0, 7);

    bytes least_of_major_type_1 = encoded(greatest<std::uint64_t>);
    const std::byte major_type_1{1U << 5};
    least_of_major_type_1.front() |= major_type_1;
    structs_read(least_of_major_type_1, -std::ldexp(1.0, 64));
    structs_read(least_of_major_type_1, -std::ldexp(1.0F, 64));
}

// An alternative of an integer type is the nearer one for an integer. A floating-point alternative takes it
// only where no alternative has an integer type.
TEST_CASE("an integer goes into the floating-point alternative of a variant that has no integer alternative")
{
    using text_or_number = std::variant<std::string, double>;
    using small_or_number = std::variant<std::uint8_t, double>;
    structs_read(encoded(5), text_or_number{5.0});
    structs_read(encoded(-5), text_or_number{-5.0});
    structs_read(encoded(5), std::optional<double>{5.0});
    structs_read(encoded(5), std::variant<std::string, std::optional<double>>{std::optional<double>{5.0}});
    structs_read(encoded(5), small_or_number{std::uint8_t{5}});
    structs_read(encoded(5.0), small_or_number{5.0});
    structs_refuse<small_or_number>(encoded(300), errc::result_out_of_range, 0, small_or_number{7.0});
    structs_refuse<text_or_number>(encoded(greatest<std::uint64_t>), errc::result_out_of_range, 0,
                                   text_or_number{7.0});
    structs_refuse<text_or_number>(encoded(true), errc::incorrect_type, 0, text_or_number{7.0});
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
