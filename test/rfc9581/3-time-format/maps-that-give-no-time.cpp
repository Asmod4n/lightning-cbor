#include "extended_times.hpp"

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
