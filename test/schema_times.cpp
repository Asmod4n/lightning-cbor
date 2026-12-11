#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <span>
#include <vector>

namespace
{

using std::chrono::microseconds, std::chrono::milliseconds, std::chrono::nanoseconds, std::chrono::seconds;
template <class D> using time_of = std::chrono::sys_time<D>;

template <class T> struct holds {
    T value;
    bool operator==(const holds &) const = default;
};
struct holds_nothing {
};
struct times {
    time_of<nanoseconds> fine;
    time_of<milliseconds> coarse;
    microseconds lap;
    seconds whole;
    std::vector<time_of<microseconds>> stamps;
    std::uint8_t last;
    bool operator==(const times &) const = default;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

template <class T> void it_comes_back_in_both_modes_and_every_cut_fails(const T &value)
{
    const std::vector<std::byte> bytes = encoded(holds<T>{value});
    holds<T> verified{}, unverified{};
    auto a = cbor::schema::decode(bytes, verified);
    auto b = cbor::schema::unverified_decode(bytes, unverified);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a.offset == bytes.size());
    CHECK(verified.value == value);
    CHECK(unverified.value == value);
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        holds<T> cut{};
        CHECK_FALSE(cbor::schema::decode(std::span{bytes}.first(kept), cut));
        CHECK_FALSE(cbor::schema::unverified_decode(std::span{bytes}.first(kept), cut));
    }
}

// The bytes of a time of nanoseconds in the struct `holds`, with the seconds and the fraction that are given, also
// where the encoder of cbor::schema never writes them. The bytes of the two numbers are taken from what the
// library writes for an integer of 64 bits and for one of 32 bits, which stand last in their struct as the two
// numbers stand last in the time.

}
template <class T> struct cbor::describe_members<holds<T>> {
    static constexpr std::uint64_t tag_number{2101};
};
CBOR_DEFINE_TYPE_MEMBERS(holds_nothing, 2101);
CBOR_DEFINE_TYPE_MEMBERS(times, 2102);
namespace
{

std::vector<std::byte> a_time_of_nanoseconds_with(std::int64_t whole_seconds, std::uint32_t fraction)
{
    std::vector<std::byte> bytes = encoded(holds<time_of<nanoseconds>>{});
    const std::vector<std::byte> of_the_seconds = encoded(holds<std::int64_t>{whole_seconds});
    const std::vector<std::byte> of_the_fraction = encoded(holds<std::uint32_t>{fraction});
    const std::size_t size_of_the_seconds = 1 + sizeof(std::int64_t);
    const std::size_t size_of_the_fraction = 1 + sizeof(std::uint32_t);
    const std::size_t size_of_the_key_of_the_fraction = 1;
    std::ranges::copy(std::span{of_the_fraction}.last(size_of_the_fraction), std::span{bytes}.last(size_of_the_fraction).begin());
    std::ranges::copy(std::span{of_the_seconds}.last(size_of_the_seconds),
                      std::span{bytes}
                          .last(size_of_the_fraction + size_of_the_key_of_the_fraction + size_of_the_seconds)
                          .first(size_of_the_seconds)
                          .begin());
    return bytes;
}

}

// RFC 9581 gives a time and a duration as whole seconds and a fraction. The bounds of each duration, a time just
// before the epoch and a negative time with a fraction are the values where the floor of the seconds and the
// fraction that is never negative can go wrong.
TEST_CASE_TEMPLATE("a time and a duration of RFC 9581 come back from cbor::schema at their bounds", D, milliseconds, microseconds,
                   nanoseconds, seconds)
{
    for (const D value : {D::min(), D::max(), D::zero(), D{-1}, D{1}, std::chrono::duration_cast<D>(milliseconds{-2500}),
                          std::chrono::duration_cast<D>(milliseconds{1363896240500})}) {
        it_comes_back_in_both_modes_and_every_cut_fails(value);
        if constexpr (!std::same_as<D, seconds>)
            it_comes_back_in_both_modes_and_every_cut_fails(time_of<D>{value});
    }
}

// Every item of cbor::schema has a fixed size. RFC 9581 section 3: the tag (3 bytes), a map of one or two pairs
// (1 byte), the key 1 (1 byte), the seconds (9 bytes), and for a fraction its key (1 byte) and 4 bytes behind a
// head (5 bytes). The struct around it adds the same bytes to each, so two sizes differ by what the items differ.
TEST_CASE("an item of RFC 9581 in cbor::schema has 20 bytes with a fraction and 14 bytes without")
{
    const std::size_t bytes_of_the_fraction_and_its_key = 6;
    const std::size_t with_a_fraction = encoded(holds<nanoseconds>{}).size();
    CHECK(encoded(holds<time_of<milliseconds>>{}).size() == with_a_fraction);
    CHECK(encoded(holds<microseconds>{}).size() == with_a_fraction);
    CHECK(encoded(holds<seconds>{}).size() + bytes_of_the_fraction_and_its_key == with_a_fraction);
    const std::size_t bytes_with_a_fraction = 20;
    const std::size_t bytes_of_an_empty_struct = encoded(holds_nothing{}).size();
    CHECK(with_a_fraction - bytes_of_an_empty_struct == bytes_with_a_fraction);
}

// The bytes are an RFC 9581 item for every other reader. cbor::structs is such a reader: it takes the struct as
// a tagged array and the time by its tag and its keys.
TEST_CASE("cbor::structs reads the times that cbor::schema wrote")
{
    const time_of<nanoseconds> fine{nanoseconds{-1}};
    const milliseconds lap{-2500};
    const std::vector<std::byte> bytes_of_the_time = encoded(holds<time_of<nanoseconds>>{fine});
    cbor::tagged_item<std::vector<time_of<nanoseconds>>, 2101> read{};
    REQUIRE(cbor::structs::decode(bytes_of_the_time, read));
    CHECK(read.content == std::vector{fine});
    const std::vector<std::byte> bytes_of_the_duration = encoded(holds<milliseconds>{lap});
    cbor::tagged_item<std::vector<milliseconds>, 2101> read_duration{};
    REQUIRE(cbor::structs::decode(bytes_of_the_duration, read_duration));
    CHECK(read_duration.content == std::vector{lap});
}

// The verified read checks each head: the tag tells a time from a duration, and the key of the fraction tells
// the unit. Bytes of another unit must not become a time that is wrong by a factor of 1000.
TEST_CASE("the verified read of cbor::schema refuses a time of another unit and a duration where a time stands")
{
    holds<time_of<nanoseconds>> value{};
    auto of_another_unit = cbor::schema::decode(encoded(holds<time_of<microseconds>>{time_of<microseconds>{microseconds{5}}}), value);
    CHECK_FALSE(of_another_unit);
    CHECK(of_another_unit.ec == cbor::errc::incorrect_type);
    auto a_duration = cbor::schema::decode(encoded(holds<nanoseconds>{nanoseconds{5}}), value);
    CHECK_FALSE(a_duration);
    CHECK(a_duration.ec == cbor::errc::incorrect_type);
    auto with_no_fraction = cbor::schema::decode(encoded(holds<seconds>{seconds{5}}), value);
    CHECK_FALSE(with_no_fraction);
    CHECK(value == holds<time_of<nanoseconds>>{});
}

// A peer can send seconds that nanoseconds of 64 bits do not hold, and a fraction of a whole second or more.
// The verified read refuses both with their kind. The unverified read checks no value: it must give some time,
// with no overflow of the signed count, which the sanitizer of the test build would report.
TEST_CASE("the verified read refuses a time outside the range, and the unverified read gives a time within it")
{
    const std::int64_t two_to_the_power_33 = std::int64_t{1} << 33;
    const std::int64_t two_to_the_power_62 = std::int64_t{1} << 62;
    const std::uint32_t a_fraction_of_three_seconds = 3'000'000'000;
    const std::uint32_t a_fraction_in_range = 70'000;
    const std::uint32_t the_greatest_fraction = 999'999'999;

    const std::vector<std::byte> in_range = a_time_of_nanoseconds_with(two_to_the_power_33, a_fraction_in_range);
    holds<time_of<nanoseconds>> value{};
    REQUIRE(cbor::schema::decode(in_range, value));
    CHECK(value.value == time_of<nanoseconds>{seconds{two_to_the_power_33} + nanoseconds{a_fraction_in_range}});
    CHECK(in_range == encoded(value));

    for (const std::int64_t whole_seconds : {two_to_the_power_62, -two_to_the_power_62}) {
        const std::vector<std::byte> bytes = a_time_of_nanoseconds_with(whole_seconds, a_fraction_in_range);
        auto verified = cbor::schema::decode(bytes, value);
        CHECK_FALSE(verified);
        CHECK(verified.ec == cbor::errc::value_out_of_range);
        holds<time_of<nanoseconds>> some{};
        REQUIRE(cbor::schema::unverified_decode(bytes, some));
        CHECK(some.value == (whole_seconds > 0 ? time_of<nanoseconds>::max() : time_of<nanoseconds>::min()));
    }

    const std::vector<std::byte> with_a_long_fraction = a_time_of_nanoseconds_with(two_to_the_power_33, a_fraction_of_three_seconds);
    auto verified = cbor::schema::decode(with_a_long_fraction, value);
    CHECK_FALSE(verified);
    CHECK(verified.ec == cbor::errc::value_out_of_range);
    holds<time_of<nanoseconds>> some{};
    REQUIRE(cbor::schema::unverified_decode(with_a_long_fraction, some));
    CHECK(some.value == time_of<nanoseconds>{seconds{two_to_the_power_33} + nanoseconds{the_greatest_fraction}});
    // cbor::structs reads the same bytes as RFC 9581 section 3.3 allows: it carries the whole seconds of the fraction.
    cbor::tagged_item<std::vector<time_of<nanoseconds>>, 2101> carried{};
    REQUIRE(cbor::structs::decode(with_a_long_fraction, carried));
    CHECK(carried.content == std::vector{time_of<nanoseconds>{seconds{two_to_the_power_33} + nanoseconds{a_fraction_of_three_seconds}}});
}

// A time lies in the fixed part of its struct. So a path reads it and replaces it in the bytes, and a walk gives
// each time of a std::vector.
TEST_CASE("a path of cbor::schema reads and replaces a time, and a walk gives each time of a vector")
{
    const times value{time_of<nanoseconds>{nanoseconds{-1}}, time_of<milliseconds>{milliseconds{1363896240500}}, microseconds{-2500000},
                      seconds{-90}, {time_of<microseconds>{microseconds{1}}, time_of<microseconds>{microseconds{-1}}}, 9};
    std::vector<std::byte> bytes = encoded(value);
    times back{};
    REQUIRE(cbor::schema::decode(bytes, back));
    CHECK(back == value);

    time_of<milliseconds> coarse{};
    REQUIRE(cbor::schema::at_path<times, "$.coarse">(bytes, coarse));
    CHECK(coarse == value.coarse);
    seconds whole{};
    REQUIRE(cbor::schema::unverified_at_path<times, "$.whole">(bytes, whole));
    CHECK(whole == value.whole);
    time_of<microseconds> second_stamp{};
    REQUIRE(cbor::schema::at_path<times, "$.stamps[1]">(bytes, second_stamp));
    CHECK(second_stamp == value.stamps.back());
    std::vector<time_of<microseconds>> walked;
    REQUIRE(cbor::schema::at_path<times, "$.stamps[*]">(bytes, [&](const time_of<microseconds> &one) { walked.push_back(one); }));
    CHECK(walked == value.stamps);

    const microseconds another_lap{7};
    REQUIRE(cbor::schema::replace_at_path<times, "$.lap">(bytes, another_lap));
    REQUIRE(cbor::schema::decode(bytes, back));
    CHECK(back.lap == another_lap);
    CHECK(back.fine == value.fine);
    CHECK(back.whole == value.whole);
    CHECK(back.last == value.last);
}
