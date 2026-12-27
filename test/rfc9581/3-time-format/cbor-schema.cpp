#include "extended_times.hpp"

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
