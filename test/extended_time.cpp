#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

using std::chrono::milliseconds, std::chrono::microseconds, std::chrono::nanoseconds, std::chrono::seconds;
template <class D> using sys = std::chrono::sys_time<D>;

struct sample {
    sys<milliseconds> at;
    nanoseconds took;
    seconds limit;
    bool operator==(const sample &) const = default;
};

template <class T> constexpr bool the_value_comes_back(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T read{};
    auto r = cbor::structs::decode(encoded, read);
    return r && r.offset == encoded.size() && read == value;
}

// The compiler runs the write and the read at both ends of each type; a constant expression refuses a signed
// overflow, so the split into seconds and a fraction and the way back overflow nowhere.
template <class D> constexpr bool it_holds_at_the_ends_of()
{
    return the_value_comes_back(D::min()) && the_value_comes_back(D::max()) && the_value_comes_back(D::zero()) &&
           the_value_comes_back(D{-1}) && the_value_comes_back(D{1}) && the_value_comes_back(D::min() + D{1}) &&
           the_value_comes_back(D::max() - D{1});
}
template <class D> constexpr bool a_time_holds_at_the_ends_of()
{
    return the_value_comes_back(sys<D>::min()) && the_value_comes_back(sys<D>::max()) && the_value_comes_back(sys<D>{}) &&
           the_value_comes_back(sys<D>{D{-1}}) && the_value_comes_back(sys<D>{D{-1500}});
}
static_assert(it_holds_at_the_ends_of<seconds>() && it_holds_at_the_ends_of<milliseconds>());
static_assert(it_holds_at_the_ends_of<microseconds>() && it_holds_at_the_ends_of<nanoseconds>());
static_assert(a_time_holds_at_the_ends_of<milliseconds>() && a_time_holds_at_the_ends_of<microseconds>());
static_assert(a_time_holds_at_the_ends_of<nanoseconds>());

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The head of a map of `pairs` pairs as the library writes it: a map of that many small keys, cut behind its head.
std::vector<std::byte> head_of_a_map_of(std::uint8_t pairs)
{
    std::map<std::uint8_t, bool> filler;
    for (std::uint8_t key = 0; key < pairs; ++key)
        filler.emplace(key, true);
    std::vector<std::byte> head = encoded(filler);
    head.resize(head.size() - pairs * (encoded(std::uint8_t{0}).size() + encoded(true).size()));
    return head;
}

template <class K, class V> std::vector<std::byte> a_pair(const K &key, const V &value)
{
    std::vector<std::byte> bytes = encoded(key);
    bytes.append_range(encoded(value));
    return bytes;
}

// The tag head of T as the library writes it, followed by a map of the given pairs. The tag head is the part
// of an item of T before the head of its map.
template <class T> std::vector<std::byte> under_the_tag_of(const std::vector<std::vector<std::byte>> &pairs)
{
    const std::vector<std::byte> whole = encoded(T{});
    const std::uint8_t pairs_of_the_type = std::same_as<T, seconds> ? 1 : 2;
    const auto map_of_the_type = std::ranges::search(whole, head_of_a_map_of(pairs_of_the_type));
    std::vector<std::byte> item(whole.begin(), map_of_the_type.begin());
    item.append_range(head_of_a_map_of(static_cast<std::uint8_t>(pairs.size())));
    for (const std::vector<std::byte> &pair : pairs)
        item.append_range(pair);
    return item;
}

constexpr std::int8_t base = 1;
constexpr std::int8_t milli = -3;
constexpr std::int8_t micro = -6;
constexpr std::int8_t nano = -9;
constexpr std::int8_t atto = -18;

template <class T> cbor::decode_result read_from(const std::vector<std::vector<std::byte>> &pairs, T &value)
{
    return cbor::structs::decode(under_the_tag_of<T>(pairs), value);
}

}

// The declaration of decode says: key 1 holds the whole seconds and one of the keys -3 to -18 the fraction. The
// pairs stand in any order, and an integer has any width.
TEST_CASE("an extended time reads its seconds and its fraction from the map")
{
    sys<milliseconds> at{};
    REQUIRE(read_from({a_pair(base, std::int64_t{10}), a_pair(milli, std::uint32_t{250})}, at));
    CHECK(at.time_since_epoch() == milliseconds{10250});
    REQUIRE(read_from({a_pair(milli, std::uint8_t{7}), a_pair(base, std::int8_t{-2})}, at));
    CHECK(at.time_since_epoch() == milliseconds{-1993});
    REQUIRE(read_from({a_pair(base, std::uint16_t{3})}, at));
    CHECK(at.time_since_epoch() == milliseconds{3000});
    // A coarser and a finer key give the same time where no digit is lost.
    REQUIRE(read_from({a_pair(base, std::int64_t{1}), a_pair(micro, std::uint32_t{500000})}, at));
    CHECK(at.time_since_epoch() == milliseconds{1500});
    sys<nanoseconds> fine{};
    REQUIRE(read_from({a_pair(base, std::int64_t{1}), a_pair(milli, std::uint32_t{2})}, fine));
    CHECK(fine.time_since_epoch() == nanoseconds{1002000000});
    REQUIRE(read_from({a_pair(base, std::int64_t{0}), a_pair(atto, std::uint64_t{5000000000})}, fine));
    CHECK(fine.time_since_epoch() == nanoseconds{5});
    // A floating-point number with no fraction is a base time where no fraction key stands.
    REQUIRE(read_from({a_pair(base, 851042397.0)}, at));
    CHECK(at.time_since_epoch() == seconds{851042397});
    // RFC 9581 sets no bound on the fraction; the whole seconds in it go to the base time (section 3.3).
    REQUIRE(read_from({a_pair(base, std::int64_t{1}), a_pair(milli, std::uint32_t{2500})}, at));
    CHECK(at.time_since_epoch() == milliseconds{3500});

    seconds whole{};
    REQUIRE(read_from({a_pair(base, std::int64_t{-90})}, whole));
    CHECK(whole == seconds{-90});
    REQUIRE(read_from({a_pair(base, std::int64_t{4}), a_pair(nano, std::uint32_t{0})}, whole));
    CHECK(whole == seconds{4});
}

// A fraction that the type cannot hold is refused, and so is a value outside of the type.
TEST_CASE("an extended time refuses a fraction finer than its type and a value outside of it")
{
    sys<milliseconds> at{milliseconds{5}};
    auto finer = read_from({a_pair(base, std::int64_t{1}), a_pair(micro, std::uint32_t{500001})}, at);
    CHECK(finer.ec == cbor::errc::result_out_of_range);
    CHECK(at == sys<milliseconds>{});
    seconds whole{};
    CHECK(read_from({a_pair(base, std::int64_t{1}), a_pair(milli, std::uint32_t{1})}, whole).ec == cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, 1.5)}, at).ec == cbor::errc::result_out_of_range);

    // The ends of the type, one unit past each, and seconds that no product holds.
    using limits = std::numeric_limits<std::int64_t>;
    const std::int64_t greatest_seconds = std::chrono::duration_cast<seconds>(milliseconds::max()).count();
    const std::int64_t least_seconds = std::chrono::floor<seconds>(milliseconds::min()).count();
    const auto greatest_fraction = static_cast<std::uint32_t>((milliseconds::max() % seconds{1}).count());
    const auto least_fraction = static_cast<std::uint32_t>((milliseconds::min() % seconds{1} + seconds{1}).count());
    milliseconds took{};
    REQUIRE(read_from({a_pair(base, greatest_seconds), a_pair(milli, greatest_fraction)}, took));
    CHECK(took == milliseconds::max());
    REQUIRE(read_from({a_pair(base, least_seconds), a_pair(milli, least_fraction)}, took));
    CHECK(took == milliseconds::min());
    CHECK(read_from({a_pair(base, greatest_seconds), a_pair(milli, greatest_fraction + 1)}, took).ec == cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, least_seconds), a_pair(milli, least_fraction - 1)}, took).ec == cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, limits::max()), a_pair(milli, std::uint32_t{0})}, took).ec == cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, limits::min()), a_pair(milli, std::uint32_t{0})}, took).ec == cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, limits::max()), a_pair(atto, std::numeric_limits<std::uint64_t>::max())}, took).ec ==
          cbor::errc::result_out_of_range);
    CHECK(read_from({a_pair(base, std::uint64_t{1} << 63)}, took).ec == cbor::errc::result_out_of_range);
    CHECK(took == milliseconds{});
}

// RFC 9581 section 3: an unsigned key that is not implemented is an error, and every other negative key and
// every text key is passed. Sections 3.3 and 3.4: one fraction key and one timescale key at most; with a
// fraction key the base time is an integer.
TEST_CASE("an extended time follows the rules of RFC 9581 for its keys")
{
    sys<milliseconds> at{};
    const std::vector<std::byte> seconds_of_the_example = a_pair(base, std::int64_t{851042397});
    // The example of section 3.7: a time zone hint under key -10 and a map of suffixes under key -11.
    REQUIRE(read_from({seconds_of_the_example, a_pair(std::int8_t{-10}, std::string{"America/Los_Angeles"}),
                       a_pair(std::int8_t{-11}, std::map<std::string, std::string>{{"u-ca", "hebrew"}})}, at));
    CHECK(at.time_since_epoch() == seconds{851042397});
    // The examples of section 3.5.4: an uncertainty under key -7, as a map and as a number.
    REQUIRE(read_from({seconds_of_the_example, a_pair(std::int8_t{-7}, std::map<std::int8_t, std::uint8_t>{{-9, 20}})}, at));
    REQUIRE(read_from({a_pair(std::int8_t{-7}, 0.5), seconds_of_the_example}, at));
    REQUIRE(read_from({a_pair(std::string{"experiment"}, std::vector<std::string>{"a", "b"}), seconds_of_the_example}, at));
    REQUIRE(read_from({a_pair(std::int64_t{-4000000000}, true), seconds_of_the_example}, at));
    CHECK(at.time_since_epoch() == seconds{851042397});

    // The timescale: UTC under each of its three keys; TAI is not the timescale of std::chrono::sys_time.
    for (const std::int8_t timescale : {std::int8_t{-1}, std::int8_t{-13}, std::int8_t{13}}) {
        REQUIRE(read_from({seconds_of_the_example, a_pair(timescale, std::uint8_t{0})}, at));
        auto tai = read_from({seconds_of_the_example, a_pair(timescale, std::uint8_t{1})}, at);
        CHECK(tai.ec == cbor::errc::result_out_of_range);
        CHECK(read_from({a_pair(timescale, std::string{"x"}), seconds_of_the_example}, at).ec == cbor::errc::incorrect_type);
    }
    CHECK(read_from({seconds_of_the_example, a_pair(std::int8_t{-1}, std::uint8_t{0}), a_pair(std::int8_t{13}, std::uint8_t{0})},
                    at).ec == cbor::errc::duplicate_key);

    // Unsigned keys that the library does not implement: the base times of keys 4 and 5, the critical keys 10
    // and 11, and a key that no registry holds.
    for (const std::uint8_t key : {std::uint8_t{0}, std::uint8_t{4}, std::uint8_t{5}, std::uint8_t{10}, std::uint8_t{11},
                                   std::uint8_t{200}}) {
        auto r = read_from({seconds_of_the_example, a_pair(key, std::string{"x"})}, at);
        CHECK(r.ec == cbor::errc::incorrect_type);
    }
    CHECK(read_from({seconds_of_the_example, a_pair(true, true)}, at).ec == cbor::errc::incorrect_type);

    CHECK(read_from({seconds_of_the_example, seconds_of_the_example}, at).ec == cbor::errc::duplicate_key);
    CHECK(read_from({seconds_of_the_example, a_pair(milli, std::uint8_t{1}), a_pair(nano, std::uint8_t{1})}, at).ec ==
          cbor::errc::duplicate_key);
    CHECK(read_from({a_pair(milli, std::uint8_t{1})}, at).ec == cbor::errc::key_not_found);
    CHECK(read_from({}, at).ec == cbor::errc::key_not_found);
    // A float as the base time beside a fraction key, in both orders.
    CHECK(read_from({a_pair(base, 2.0), a_pair(milli, std::uint8_t{1})}, at).ec == cbor::errc::incorrect_type);
    CHECK(read_from({a_pair(milli, std::uint8_t{1}), a_pair(base, 2.0)}, at).ec == cbor::errc::incorrect_type);
    CHECK(read_from({a_pair(base, std::string{"now"})}, at).ec == cbor::errc::incorrect_type);
    CHECK(read_from({seconds_of_the_example, a_pair(milli, std::int8_t{-1})}, at).ec == cbor::errc::incorrect_type);
    CHECK(at == sys<milliseconds>{});

    // A time is no duration and a duration no time; an array is no map.
    milliseconds took{};
    CHECK(cbor::structs::decode(encoded(sys<milliseconds>{}), took).ec == cbor::errc::incorrect_type);
    CHECK(cbor::structs::decode(encoded(milliseconds{}), at).ec == cbor::errc::incorrect_type);
}

// A map that claims more pairs than its bytes hold is refused before the loop, and every cut is an error at the
// end of the bytes.
TEST_CASE("an extended time refuses a count without its pairs and every cut")
{
    sys<nanoseconds> at{};
    std::vector<std::byte> many = under_the_tag_of<sys<nanoseconds>>({a_pair(base, std::int64_t{1})});
    const std::vector<std::byte> one_pair = a_pair(base, std::int64_t{1});
    many.resize(many.size() - one_pair.size() - head_of_a_map_of(1).size());
    many.append_range(head_of_a_map_of(23));
    many.append_range(one_pair);
    auto r = cbor::structs::decode(many, at);
    CHECK(r.ec == cbor::errc::unexpected_end);

    const sample one{sys<milliseconds>{milliseconds{1700000000123}}, nanoseconds{-1}, seconds{30}};
    const std::vector<std::byte> whole = encoded(one);
    for (std::size_t kept = 0; kept < whole.size(); ++kept) {
        const std::vector<std::byte> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(kept));
        sample read = one;
        auto of_the_cut = cbor::structs::decode(cut, read);
        CHECK(of_the_cut.ec == cbor::errc::unexpected_end);
        CHECK(of_the_cut.offset == kept);
        CHECK(read == sample{});
    }
}

// RFC 9581, section 3: the content of tag 1001 is a map. An array behind the tag is another type, and the error
// stands at the array. The input is a time of the library with its map head changed to the head of an array of
// two items.
TEST_CASE("an extended time refuses an array behind its tag")
{
    std::vector<std::byte> bytes = under_the_tag_of<sys<milliseconds>>({a_pair(base, std::int64_t{1}), a_pair(milli, std::uint8_t{1})});
    const std::size_t place_of_the_map = under_the_tag_of<sys<milliseconds>>({}).size() - head_of_a_map_of(0).size();
    bytes.at(place_of_the_map) = encoded(std::tuple<std::uint8_t, std::uint8_t>{}).front();
    sys<milliseconds> at{milliseconds{5}};
    auto r = cbor::structs::decode(bytes, at);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_map);
    CHECK(at == sys<milliseconds>{});
}

// The bytes can end inside the value of the timescale, inside a text key that is passed, and inside the value of
// a negative key that is passed. Each cut is an error at the end of the bytes. The base time of five bytes
// keeps the count of pairs within the bytes, so the error comes from the pair that the cut breaks.
TEST_CASE("an extended time gives each cut inside a pair at the end of the bytes")
{
    const std::vector<std::byte> base_time = a_pair(base, std::uint32_t{1000000});
    const std::size_t octets_after_the_cut = 3;
    std::vector<std::byte> in_the_timescale = under_the_tag_of<sys<milliseconds>>({base_time, a_pair(std::uint8_t{13}, std::uint8_t{0})});
    in_the_timescale.pop_back();
    std::vector<std::byte> in_a_text_key = under_the_tag_of<sys<milliseconds>>({base_time, a_pair(std::string{"abcdef"}, true)});
    in_a_text_key.resize(in_a_text_key.size() - octets_after_the_cut);
    std::vector<std::byte> in_a_passed_value =
        under_the_tag_of<sys<milliseconds>>({base_time, a_pair(std::int8_t{-2}, std::string{"abcdef"})});
    in_a_passed_value.resize(in_a_passed_value.size() - octets_after_the_cut);
    for (const std::vector<std::byte> &cut : {in_the_timescale, in_a_text_key, in_a_passed_value}) {
        sys<milliseconds> at{milliseconds{5}};
        auto r = cbor::structs::decode(cut, at);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == cut.size());
        CHECK(at == sys<milliseconds>{});
    }
}

// encode into a destination of fixed size writes the heads of an extended time through another sink than the
// encode into a std::vector. Both must write the same bytes, also for a time before the epoch.
TEST_CASE("an extended time writes the same bytes into a std::array and into a std::vector")
{
    const sys<milliseconds> before_the_epoch{milliseconds{-1500}};
    std::array<std::byte, 32> fixed{};
    const auto r = cbor::structs::encode(fixed, before_the_epoch);
    REQUIRE(r);
    const std::vector<std::byte> grown = encoded(before_the_epoch);
    CHECK(r.offset == grown.size());
    CHECK(std::ranges::equal(std::span{fixed}.first(r.offset), grown));
    sys<milliseconds> read{};
    REQUIRE(cbor::structs::decode(std::span{fixed}.first(r.offset), read));
    CHECK(read == before_the_epoch);
}

// The encode into a std::vector collects the bytes in blocks. A list of many times is longer than one block,
// so a head of a time falls where the block is full. The list must come back whole.
TEST_CASE("a list of times longer than a block of the encode comes back")
{
    std::vector<sys<milliseconds>> times;
    const std::int64_t count_of_times = 100;
    for (std::int64_t i = 0; i < count_of_times; ++i)
        times.emplace_back(milliseconds{(i - count_of_times / 2) * 1000003});
    const std::vector<std::byte> bytes = encoded(times);
    std::vector<sys<milliseconds>> read;
    auto r = cbor::structs::decode(bytes, read);
    REQUIRE(r);
    CHECK(r.offset == bytes.size());
    CHECK(read == times);
}

// Both kinds stand where a data item stands, and each is an alternative of a variant that its tag selects; a
// std::chrono::sys_seconds beside them stays tag 1.
TEST_CASE("an extended time and a duration stand where a data item stands")
{
    const sample one{sys<milliseconds>{milliseconds{-1}}, nanoseconds{999999999}, seconds{-5}};
    CHECK(the_value_comes_back(one));
    CHECK(the_value_comes_back(std::vector<sample>{one, sample{}, one}));
    CHECK(the_value_comes_back(std::map<std::string, microseconds>{{"a", microseconds{-1500001}}}));
    using moment = std::variant<std::chrono::sys_seconds, sys<microseconds>, milliseconds>;
    CHECK(the_value_comes_back(moment{std::chrono::sys_seconds{seconds{7}}}));
    CHECK(the_value_comes_back(moment{sys<microseconds>{microseconds{-7}}}));
    CHECK(the_value_comes_back(moment{milliseconds{1234}}));
    moment read;
    auto with_tai = cbor::structs::decode(
        under_the_tag_of<milliseconds>({a_pair(base, std::int64_t{1}), a_pair(std::int8_t{13}, std::uint8_t{1})}), read);
    CHECK(with_tai.ec == cbor::errc::result_out_of_range);

    const std::vector<std::byte> bytes = encoded(std::vector<sample>{sample{}, one});
    nanoseconds took{};
    REQUIRE(cbor::structs::at_path<"$[1].took">(bytes, took));
    CHECK(took == one.took);
}

// RFC 9581 says that an extended time with key 1 alone means what tag 1 means. A peer that writes every time as
// tag 1001 must be readable by a program that keeps whole seconds, and a fraction that the type cannot hold must
// not be dropped without a word.
TEST_CASE("a sys_seconds reads an extended time that has no fraction")
{
    using namespace std::chrono;
    std::vector<std::byte> whole;
    cbor::structs::encode(whole, sys_time<milliseconds>{milliseconds{1363896240000}});
    sys_seconds read{};
    auto r = cbor::structs::decode(whole, read);
    REQUIRE(r);
    CHECK(r.offset == whole.size());
    CHECK(read == sys_seconds{seconds{1363896240}});

    std::vector<std::byte> before_the_epoch;
    cbor::structs::encode(before_the_epoch, sys_time<milliseconds>{milliseconds{-90000}});
    REQUIRE(cbor::structs::decode(before_the_epoch, read));
    CHECK(read == sys_seconds{seconds{-90}});

    std::vector<std::byte> with_a_fraction;
    cbor::structs::encode(with_a_fraction, sys_time<milliseconds>{milliseconds{1363896240500}});
    sys_seconds refused{seconds{7}};
    auto f = cbor::structs::decode(with_a_fraction, refused);
    CHECK(!f);
    CHECK(f.ec == cbor::errc::result_out_of_range);

    for (std::size_t kept = 0; kept < whole.size(); ++kept) {
        sys_seconds cut{};
        auto c = cbor::structs::decode(std::span{whole}.first(kept), cut);
        CHECK(!c);
        CHECK(c.ec == cbor::errc::unexpected_end);
    }
}
