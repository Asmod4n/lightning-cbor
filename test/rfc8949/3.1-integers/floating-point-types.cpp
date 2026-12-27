#include "numbers.hpp"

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
