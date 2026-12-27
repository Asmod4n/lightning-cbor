#include "extended_times.hpp"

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
