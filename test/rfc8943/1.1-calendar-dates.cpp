#include "times.hpp"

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
