// Points in time, durations and dates: tag 1 of RFC 8949, tag 100 of RFC 8943 and the tags 1001 and 1002 of
// RFC 9581. A row is a value and its bytes, or an item that a peer sends and what the type makes of it.
#include "ways.hpp"

#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace
{

using namespace std::chrono;
using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::encoded;
using ways::every_way;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using int64_limits = std::numeric_limits<std::int64_t>;

constexpr year_month_day first_day{year{1970} / month{1} / day{1}};
constexpr sys_seconds seven{seconds{7}};

// The compiler runs every way at both ends of a type, so no sum of seconds and a fraction has an overflow.
template <class T>
constexpr bool the_ends_hold_at_compile_time =
    holds_at_compile_time(T::min()) && holds_at_compile_time(T::max());
static_assert(the_ends_hold_at_compile_time<sys_seconds> && the_ends_hold_at_compile_time<seconds>);
static_assert(the_ends_hold_at_compile_time<sys_time<milliseconds>> &&
              the_ends_hold_at_compile_time<nanoseconds>);

// The tag head of T as the library writes it, and then an item of another type.
bytes under_tag_1(const auto &content)
{
    return joined(ways::the_first(1, encoded(sys_seconds{})), encoded(content));
}
bytes under_tag_100(const auto &content)
{
    return joined(ways::the_first(2, encoded(first_day)), encoded(content));
}

} // namespace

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

// RFC 8943, section 1.1.1, Table 1, gives the first two dates with their counts of days.
TEST_CASE("a year_month_day is tag 100 and the count of days since 1970-01-01")
{
    const year_month_day least{year::min() / month{1} / day{1}};
    const year_month_day greatest{year::max() / month{12} / day{31}};
    const auto days_of = [](const year_month_day &date) {
        return static_cast<std::int32_t>(sys_days{date}.time_since_epoch().count());
    };
    CHECK(every_way(year{1940} / month{10} / day{9}, first_day) == under_tag_100(-10676));
    CHECK(every_way(year{1980} / month{12} / day{8}, first_day) == under_tag_100(3994));
    CHECK(every_way(least, first_day) == under_tag_100(days_of(least)));
    CHECK(every_way(greatest, first_day) == under_tag_100(days_of(greatest)));
    CHECK(every_way(year{2024} / month{2} / day{29}, first_day) == under_tag_100(19782));
    for (const std::int64_t refused : {std::int64_t{days_of(least)} - 1, std::int64_t{days_of(greatest)} + 1,
                                       int64_limits::min(), int64_limits::max()})
        structs_refuse<year_month_day>(under_tag_100(refused), errc::result_out_of_range, 2, first_day);
    structs_refuse<year_month_day>(under_tag_100(1.0), errc::incorrect_type, 2, first_day);
    structs_refuse<year_month_day>(under_tag_1(1), errc::incorrect_type, 0, first_day);

    // In cbor::schema the days take the four bytes of an int32 behind the tag head.
    const std::size_t place = ways::place_in_the_struct<year_month_day>;
    const bytes message = schema_message(first_day);
    for (const std::int32_t refused :
         {days_of(least) - 1, days_of(greatest) + 1, std::numeric_limits<std::int32_t>::max()})
        schema_refuses<year_month_day>(changed(message, place + 2, ways::schema_item(refused)),
                                       errc::result_out_of_range, place + 2);
    schema_refuses<year_month_day>(changed(message, place + 2, ways::schema_item(1.5F)), errc::incorrect_type,
                                   place + 2);
    schema_refuses<year_month_day>(changed(message, place, under_tag_1(1)), errc::incorrect_type, place);
}

// The declarations say that encode throws for a date that is no date, and that a std::vector keeps its bytes.
TEST_CASE("a date that is no date of the calendar is not written")
{
    const year_month_day no_date{year{2023} / month{2} / day{30}};
    const bytes before = encoded(std::uint8_t{1});
    bytes grown = before;
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(cbor::structs::encode(grown, std::tuple{std::uint8_t{2}, no_date}),
                    std::invalid_argument);
    CHECK_THROWS_AS(cbor::schema::encode(grown, ways::in_a_struct(no_date)), std::invalid_argument);
    CHECK(grown == before);
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(fixed, no_date), std::invalid_argument);
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, ways::in_a_struct(no_date)),
                    std::invalid_argument);
}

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

// The declaration of decode says that it passes tag 55799 of self-described CBOR (RFC 8949, section 3.4.6) at
// the start of the input. The library keeps that number, so its head is the head of tag 55798 with one added
// to the last byte.
TEST_CASE("decode passes the tag of self-described CBOR at the start, once and more")
{
    bytes head = encoded(cbor::tagged_item<std::uint8_t, 55798>{0});
    head.pop_back();
    head.back() = static_cast<std::byte>(std::to_integer<unsigned>(head.back()) + 1);
    const std::string text = "self-described";
    bytes item = encoded(text);
    for (const std::size_t tags : {1U, 2U, 3U}) {
        CAPTURE(tags);
        item = joined(head, item);
        std::string read;
        const auto r = cbor::structs::decode(joined(item, head), read);
        CHECK(r);
        CHECK(r.offset == item.size());
        CHECK(read == text);
        std::string_view view;
        CHECK(cbor::structs::decode(item, view));
        CHECK(view == text);
        for (std::size_t count = 0; count < item.size(); ++count) {
            const auto cut = cbor::structs::decode(ways::the_first(count, item), read);
            CHECK(cut.ec == errc::unexpected_end);
            CHECK(cut.offset == count);
            CHECK(read.empty());
        }
        std::uint8_t of_another_type = 7;
        const auto refused = cbor::structs::decode(item, of_another_type);
        CHECK(refused.ec == errc::incorrect_type);
        CHECK(refused.offset == tags * head.size());
        CHECK(of_another_type == 0);
    }
}
