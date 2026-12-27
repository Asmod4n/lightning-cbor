#include "containers.hpp"

// The count check takes the least size of an item, so a list of the shortest items must pass it.
TEST_CASE("a container of the shortest times comes back")
{
    const std::size_t count = 700;
    using namespace std::chrono;
    every_way_but_replace(std::vector<sys_seconds>(count));
    every_way_but_replace(std::vector<sys_time<nanoseconds>>(count));
    every_way_but_replace(std::vector<seconds>(count));
    every_way_but_replace(std::vector<year_month_day>(count, sys_days{}));
}
