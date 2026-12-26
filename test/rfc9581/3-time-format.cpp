#include "times.hpp"

namespace
{

// The compiler runs every way at both ends of a type, so no sum of seconds and a fraction has an overflow.
template <class T>
constexpr bool the_ends_hold_at_compile_time =
    holds_at_compile_time(T::min()) && holds_at_compile_time(T::max());
static_assert(the_ends_hold_at_compile_time<sys_seconds> && the_ends_hold_at_compile_time<seconds>);
static_assert(the_ends_hold_at_compile_time<sys_time<milliseconds>> &&
              the_ends_hold_at_compile_time<nanoseconds>);

} // namespace

namespace
{

constexpr std::int8_t base = 1;
constexpr std::int8_t milli = -3;
constexpr std::int8_t micro = -6;
constexpr std::int8_t nano = -9;
constexpr std::int8_t atto = -18;

bytes pair(const auto &key, const auto &value)
{
    return joined(encoded(key), encoded(value));
}

// The tag head of T has three bytes. Behind it stands a map of the pairs, each as pair() gives it.
constexpr std::size_t place_of_the_map = 3;
template <class T> bytes extended(const std::vector<bytes> &pairs)
{
    std::map<std::uint8_t, bool> of_that_count;
    for (std::uint8_t i = 0; i < pairs.size(); ++i)
        of_that_count.emplace(i, true);
    bytes item =
        joined(ways::the_first(place_of_the_map, encoded(T{})), ways::the_first(1, encoded(of_that_count)));
    for (const bytes &one : pairs)
        item = joined(item, one);
    return item;
}

using fine = sys_time<nanoseconds>;
using coarse = sys_time<milliseconds>;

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

// RFC 9581, section 3: key 1 holds the base time, one of the keys -3 to -18 the fraction, and -1, -13 or 13
// the timescale. An unsigned key that is not known is an error, and a negative key and a text key are passed.
TEST_CASE("an extended time reads the maps of RFC 9581 that give a time")
{
    const auto gives = [](const std::vector<bytes> &pairs, milliseconds expected) {
        structs_read(extended<coarse>(pairs), coarse{expected});
        structs_read(extended<milliseconds>(pairs), expected);
    };
    gives({pair(base, 10), pair(milli, 250)}, 10250ms);
    gives({pair(milli, 7), pair(base, -2)}, -1993ms);
    gives({pair(base, 3)}, 3000ms);
    gives({pair(base, 1), pair(micro, 500000)}, 1500ms);
    gives({pair(base, 851042397.0)}, 851042397s);
    // Section 3.3: the whole seconds of a fraction go to the base time.
    gives({pair(base, 1), pair(milli, 2500)}, 3500ms);
    structs_read(extended<fine>({pair(base, 1), pair(milli, 2)}), fine{1002000000ns});
    structs_read(extended<fine>({pair(base, 0), pair(atto, 5000000000)}), fine{5ns});
    structs_read(extended<seconds>({pair(base, 4), pair(nano, 0)}), 4s);

    // The examples of the sections 3.5.4 and 3.7: an uncertainty, a time zone hint and suffixes.
    const bytes start = pair(base, 851042397);
    gives({start, pair(-7, std::map<int, int>{{-9, 20}})}, 851042397s);
    gives({start, pair(-10, std::string{"America/Los_Angeles"}),
           pair(-11, std::map<std::string, std::string>{{"u-ca", "hebrew"}})},
          851042397s);
    gives({pair(std::string{"experiment"}, std::vector<std::string>{"a", "b"}), start}, 851042397s);
    gives({pair(-4000000000, true), start}, 851042397s);
    for (const int utc : {-1, -13, 13})
        gives({start, pair(utc, 0)}, 851042397s);

    // RFC 9581 says that a time with key 1 alone means what tag 1 means, so a sys_seconds reads it.
    structs_read(encoded(coarse{-90s}), sys_seconds{-90s});
    structs_refuse<sys_seconds>(encoded(coarse{-90500ms}), errc::result_out_of_range, place_of_the_map,
                                seven);
    for (std::size_t count = 1; count < encoded(coarse{90s}).size(); ++count)
        structs_refuse<sys_seconds>(ways::the_first(count, encoded(coarse{90s})), errc::unexpected_end, count,
                                    seven);
}

TEST_CASE("an extended time refuses a map that gives no time of its type")
{
    const bytes start = pair(base, 851042397);
    const std::size_t first_key = place_of_the_map + 1;
    const std::size_t second_key = first_key + start.size();
    const coarse before{5ms};
    const auto refuses = [&](const std::vector<bytes> &pairs, errc code, std::size_t place,
                             std::source_location row = std::source_location::current()) {
        structs_refuse<coarse>(extended<coarse>(pairs), code, place, before, row);
        structs_refuse<milliseconds>(extended<milliseconds>(pairs), code, place, 5ms, row);
    };
    // A fraction that is finer than the type, and a value outside of the type. The place is the map where two
    // pairs together give the value.
    refuses({pair(base, 1), pair(micro, 500001)}, errc::result_out_of_range, place_of_the_map);
    refuses({pair(base, 1.5)}, errc::result_out_of_range, first_key + 1);
    refuses({pair(base, std::uint64_t{1} << 63)}, errc::result_out_of_range, first_key + 1);
    const std::int64_t greatest = floor<seconds>(milliseconds::max()).count();
    const std::int64_t least = floor<seconds>(milliseconds::min()).count();
    const std::int64_t greatest_fraction = (milliseconds::max() - seconds{greatest}).count();
    const std::int64_t least_fraction = (milliseconds::min() - seconds{least + 1} + 1s).count();
    structs_read(extended<coarse>({pair(base, greatest), pair(milli, greatest_fraction)}), coarse::max());
    structs_read(extended<coarse>({pair(base, least), pair(milli, least_fraction)}), coarse::min());
    refuses({pair(base, greatest), pair(milli, greatest_fraction + 1)}, errc::result_out_of_range,
            place_of_the_map);
    refuses({pair(base, least), pair(milli, least_fraction - 1)}, errc::result_out_of_range,
            place_of_the_map);
    refuses({pair(base, int64_limits::max()), pair(milli, 0)}, errc::result_out_of_range, place_of_the_map);
    refuses({pair(base, int64_limits::min()), pair(milli, 0)}, errc::result_out_of_range, place_of_the_map);
    refuses({pair(base, int64_limits::max()), pair(atto, std::numeric_limits<std::uint64_t>::max())},
            errc::result_out_of_range, place_of_the_map);

    // The keys of another timescale, of no timescale and of two timescales.
    for (const int timescale : {-1, -13, 13}) {
        refuses({start, pair(timescale, 1)}, errc::result_out_of_range, second_key + 1);
        refuses({start, pair(timescale, std::string{"x"})}, errc::incorrect_type, second_key + 1);
    }
    refuses({start, pair(-1, 0), pair(13, 0)}, errc::duplicate_key, second_key + 2);
    // The base times of the keys 4 and 5, the critical keys 10 and 11, a key of no registry and a key that is
    // no number.
    for (const int unknown : {0, 4, 5, 10, 11, 200})
        refuses({start, pair(unknown, std::string{"x"})}, errc::incorrect_type, second_key);
    refuses({start, pair(true, true)}, errc::incorrect_type, second_key);
    refuses({start, start}, errc::duplicate_key, second_key);
    refuses({start, pair(milli, 1), pair(nano, 1)}, errc::duplicate_key, second_key + 2);
    refuses({pair(milli, 1)}, errc::key_not_found, place_of_the_map);
    refuses({}, errc::key_not_found, place_of_the_map);
    // With a fraction the base time is an integer (section 3.3), and the fraction is not negative.
    refuses({pair(base, 2.0), pair(milli, 1)}, errc::incorrect_type, place_of_the_map);
    refuses({pair(milli, 1), pair(base, 2.0)}, errc::incorrect_type, place_of_the_map);
    refuses({pair(base, std::string{"now"})}, errc::incorrect_type, first_key + 1);
    refuses({start, pair(milli, -1)}, errc::incorrect_type, second_key + 1);

    // Another tag, and an array behind the tag.
    structs_refuse<coarse>(encoded(milliseconds{1}), errc::incorrect_type, 0, before);
    structs_refuse<milliseconds>(encoded(coarse{1ms}), errc::incorrect_type, 0, 5ms);
    const bytes an_array =
        joined(ways::the_first(place_of_the_map, encoded(before)), encoded(std::tuple{base, 1}));
    structs_refuse<coarse>(an_array, errc::incorrect_type, place_of_the_map, before);

    // The bytes end inside a timescale, a text key and a value that is passed. The count claims a pair more
    // than there is.
    for (const bytes &second :
         {pair(13, 0), pair(std::string{"abcdef"}, true), pair(-2, std::string{"abcdef"})}) {
        bytes cut = extended<coarse>({start, second});
        for (std::size_t count = second_key; count < cut.size(); ++count)
            structs_refuse<coarse>(ways::the_first(count, cut), errc::unexpected_end, count, before);
    }
    bytes claim = extended<coarse>(std::vector<bytes>(23, bytes{}));
    structs_refuse<coarse>(joined(claim, pair(base, 1)), errc::unexpected_end, claim.size() + 2, before);
}

// In cbor::schema the time is its tag head, the head of the map, key 1 with nine bytes of seconds, and the
// key of the fraction with five bytes.
TEST_CASE("cbor::schema refuses a time of another unit, of another kind and outside of its type")
{
    const bytes message = schema_message(fine{});
    const std::size_t place = ways::place_in_the_struct<fine>;
    const std::size_t place_of_the_seconds = place + 3 + 1 + 1;
    const std::size_t place_of_the_fraction = place_of_the_seconds + 9 + 1;
    schema_refuses<fine>(schema_message(sys_time<microseconds>{5us}), errc::incorrect_type,
                         place_of_the_fraction - 1);
    schema_refuses<fine>(schema_message(5ns), errc::incorrect_type, place);
    // A map of two pairs stands where the map of one pair must stand.
    schema_refuses<seconds>(schema_message(5ns), errc::incorrect_type, place + 3);

    const bytes a_fraction = ways::schema_item(std::uint32_t{70000});
    const auto with = [&](std::int64_t whole, const bytes &fraction) {
        return changed(changed(message, place_of_the_seconds, ways::schema_item(whole)),
                       place_of_the_fraction, fraction);
    };
    const std::int64_t two_to_the_62 = std::int64_t{1} << 62;
    fine read{};
    using root = decltype(ways::in_a_struct(fine{}));
    REQUIRE(cbor::schema::at_path<"$.item", root>(with(4, a_fraction), read));
    CHECK(read == fine{4s + 70000ns});
    schema_refuses<fine>(with(two_to_the_62, a_fraction), errc::result_out_of_range, place_of_the_seconds);
    schema_refuses<fine>(with(-two_to_the_62, a_fraction), errc::result_out_of_range, place_of_the_seconds);
    schema_refuses<fine>(with(4, ways::schema_item(std::uint32_t{1000000000})), errc::result_out_of_range,
                         place_of_the_seconds);
    schema_refuses<fine>(with(4, ways::schema_item(1.5F)), errc::incorrect_type, place_of_the_fraction);
    // The unverified read gives a time inside of the type.
    REQUIRE(cbor::schema::unverified_at_path<"$.item", root>(with(two_to_the_62, a_fraction), read));
    CHECK(read == fine::max());
    REQUIRE(cbor::schema::unverified_at_path<"$.item", root>(with(-two_to_the_62, a_fraction), read));
    CHECK(read == fine::min());
    // cbor::structs reads the same time.
    structs_read(ways::schema_item(fine{-1ns}), fine{-1ns});
    structs_read(ways::schema_item(-2500ms), -2500ms);
}
