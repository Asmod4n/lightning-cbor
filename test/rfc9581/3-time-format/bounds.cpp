#include "extended_times.hpp"

namespace
{

// The compiler runs every way at both ends of a type, so no sum of seconds and a fraction has an overflow.
template <class T>
constexpr bool the_ends_hold_at_compile_time =
    holds_at_compile_time(T::min()) && holds_at_compile_time(T::max());
static_assert(the_ends_hold_at_compile_time<sys_seconds> && the_ends_hold_at_compile_time<seconds>);
static_assert(the_ends_hold_at_compile_time<sys_time<milliseconds>> &&
              the_ends_hold_at_compile_time<nanoseconds>);

template <class D> void it_comes_back_at_its_bounds()
{
    for (const D value : {D::min(), D::max(), D{0}, D{-1}, D{1}, duration_cast<D>(milliseconds{-2500}),
                          duration_cast<D>(milliseconds{1363896240500})}) {
        every_way(value, D{9});
        every_way(sys_time<D>{value}, sys_time<D>{D{9}});
    }
}

} // namespace

TEST_CASE("a time and a duration with a fraction come back at the bounds of their type")
{
    it_comes_back_at_its_bounds<seconds>();
    it_comes_back_at_its_bounds<milliseconds>();
    it_comes_back_at_its_bounds<microseconds>();
    it_comes_back_at_its_bounds<nanoseconds>();
    CHECK(encoded(coarse{milliseconds{-1500}}) == extended<coarse>({pair(base, -2), pair(milli, 500)}));
    CHECK(encoded(seconds{-90}) == extended<seconds>({pair(base, -90)}));
    std::vector<fine> longer_than_a_block;
    for (int i = -50; i < 50; ++i)
        longer_than_a_block.emplace_back(nanoseconds{i * std::int64_t{1000000003}});
    ways::every_way_but_replace(longer_than_a_block);
}
