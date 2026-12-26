#include "times.hpp"

// RFC 8949, section 3.4.2: the content of tag 1 is an integer or a floating-point number.
TEST_CASE("a sys_seconds is tag 1, and it reads each number of whole seconds")
{
    for (const std::int64_t count : {int64_limits::min(), std::int64_t{-1}, std::int64_t{0},
                                     std::int64_t{200}, std::int64_t{4000000000}, int64_limits::max()})
        CHECK(every_way(sys_seconds{seconds{count}}, seven) == under_tag_1(count));
    const double two_to_the_63 = 9223372036854775808.0;
    const double infinity = std::numeric_limits<double>::infinity();
    for (const double whole :
         {-0.0, -86400.0, 1363896240.0, -two_to_the_63, std::nextafter(two_to_the_63, 0.0)})
        structs_read(under_tag_1(whole), sys_seconds{seconds{static_cast<std::int64_t>(whole)}});
    for (const double refused : {0.5, -1.5, two_to_the_63, std::nextafter(-two_to_the_63, -infinity),
                                 infinity, -infinity, std::numeric_limits<double>::quiet_NaN()})
        structs_refuse<sys_seconds>(under_tag_1(refused), errc::result_out_of_range, 1, seven);
    structs_refuse<sys_seconds>(under_tag_1(std::uint64_t{1} << 63), errc::result_out_of_range, 1, seven);
    structs_refuse<sys_seconds>(under_tag_1(std::string{"now"}), errc::incorrect_type, 1, seven);
    structs_refuse<sys_seconds>(under_tag_100(1), errc::incorrect_type, 0, seven);
    structs_refuse<sys_seconds>(encoded(1), errc::incorrect_type, 0, seven);
}
