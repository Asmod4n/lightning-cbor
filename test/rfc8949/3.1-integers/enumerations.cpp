#include "numbers.hpp"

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
