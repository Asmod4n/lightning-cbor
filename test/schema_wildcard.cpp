#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct wheel {
    std::uint16_t diameter;
    bool snow;
    bool operator==(const wheel &) const = default;
};
struct car {
    std::string make;
    std::vector<wheel> wheels;
    std::vector<std::uint16_t> sizes;
    std::optional<std::uint8_t> seats;
    std::uint32_t cc;
    bool operator==(const car &) const = default;
};
struct lot {
    std::vector<car> cars;
    std::array<std::uint8_t, 3> ids;
    std::array<wheel, 2> spare;
    std::vector<std::string> names;
    bool operator==(const lot &) const = default;
};
struct one_number {
    std::uint32_t number;
};

}
CBOR_DEFINE_TYPE_MEMBERS(wheel, 3001);
CBOR_DEFINE_TYPE_MEMBERS(car, 3002);
CBOR_DEFINE_TYPE_MEMBERS(lot, 3003);
CBOR_DEFINE_TYPE_MEMBERS(one_number, 3004);
namespace
{

const lot a_lot{{{"alpha", {{16, false}, {17, true}}, {1, 2, 3}, 4, 1100},
                 {"be", {}, {}, std::nullopt, 2200},
                 {"gamma, the long one", {{18, false}}, {9}, 5, 3300},
                 {"d", {{19, true}, {20, true}, {21, false}}, {7, 8}, std::nullopt, 4400}},
                {7, 8, 9},
                {{{14, true}, {15, false}}},
                {"first name", "", "third"}};

std::vector<std::byte> encoded_lot(const lot &from = a_lot)
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, from);
    return encoded;
}

// The numbers that a path with a selector gives to its function, read by the checked walk.
template <cbor::path_expression path, class Number> std::vector<Number> numbers_at(const std::vector<std::byte> &encoded)
{
    std::vector<Number> got;
    auto r = cbor::schema::at_path<lot, path>(encoded, [&](Number number) { got.push_back(number); });
    REQUIRE(r);
    return got;
}

// An entry of a jump table is the encoding of a uint32 with a head of one byte and four bytes behind it: the
// last five bytes of the encoding of a struct that holds one uint32.
constexpr std::size_t size_of_an_entry = 5;
std::vector<std::byte> an_entry_with(std::uint32_t offset)
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_number{offset});
    return {encoded.end() - static_cast<std::ptrdiff_t>(size_of_an_entry), encoded.end()};
}

struct counts_the_numbers {
    std::size_t calls = 0;
    void operator()(std::uint32_t) { ++calls; }
};

struct row {
    std::string name;
    std::uint32_t number;
};
struct rows {
    std::vector<row> all;
};

// The compiler runs a walk at compile time. No cut of the bytes reads outside of them: a cut gives an error,
// or the walk ended before the cut and gave every number; the numbers before an error are a prefix. The
// struct is small, so that the compiler follows every cut within its limit of steps.

}
CBOR_DEFINE_TYPE_MEMBERS(row, 3005);
CBOR_DEFINE_TYPE_MEMBERS(rows, 3006);
namespace
{

constexpr bool a_walk_gives_each_number_and_a_prefix_at_every_cut()
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, rows{{{"a", 11}, {"bc", 22}, {"", 33}}});
    const std::array<std::uint32_t, 3> every{11, 22, 33};
    for (std::size_t kept = 0; kept <= encoded.size(); ++kept) {
        std::vector<std::uint32_t> got;
        auto r = cbor::schema::at_path<rows, "$.all[*].number">(std::span<const std::byte>{encoded}.first(kept),
                                                                 [&](std::uint32_t number) { got.push_back(number); });
        if (got.size() > every.size() || !std::ranges::equal(got, std::span{every}.first(got.size())))
            return false;
        if (r ? got.size() != every.size() : r.ec != cbor::errc::unexpected_end)
            return false;
        if (kept == 0 && r)
            return false;
    }
    return true;
}
static_assert(a_walk_gives_each_number_and_a_prefix_at_every_cut());

}

// The declaration says: once for every item that the path names, in the order of the bytes, on a std::vector
// and a std::array; a text comes as a view; the offset of a success is the place of the first container that
// a selector stands on. The expectations are the members of the value that was encoded.
TEST_CASE("a walk of cbor::schema gives the members of each element of every kind of container")
{
    const std::vector<std::byte> encoded = encoded_lot();
    CHECK(numbers_at<"$.cars[*].cc", std::uint32_t>(encoded) == std::vector<std::uint32_t>{1100, 2200, 3300, 4400});
    CHECK(numbers_at<"$.cars.*.cc", std::uint32_t>(encoded) == std::vector<std::uint32_t>{1100, 2200, 3300, 4400});
    CHECK(numbers_at<"$.cars[1:3].cc", std::uint32_t>(encoded) == std::vector<std::uint32_t>{2200, 3300});
    CHECK(numbers_at<"$.cars[::3].cc", std::uint32_t>(encoded) == std::vector<std::uint32_t>{1100, 4400});
    CHECK(numbers_at<"$.cars[-1:].cc", std::uint32_t>(encoded) == std::vector<std::uint32_t>{4400});
    CHECK(numbers_at<"$.cars[2:1].cc", std::uint32_t>(encoded).empty());
    CHECK(numbers_at<"$.cars[::0].cc", std::uint32_t>(encoded).empty());
    CHECK(numbers_at<"$.cars[*].wheels[*].diameter", std::uint16_t>(encoded) ==
          std::vector<std::uint16_t>{16, 17, 18, 19, 20, 21});
    CHECK(numbers_at<"$.cars[*].wheels[1:].diameter", std::uint16_t>(encoded) == std::vector<std::uint16_t>{17, 20, 21});
    CHECK(numbers_at<"$.cars[*].sizes[*]", std::uint16_t>(encoded) == std::vector<std::uint16_t>{1, 2, 3, 9, 7, 8});
    CHECK(numbers_at<"$.cars[2].sizes[*]", std::uint16_t>(encoded) == std::vector<std::uint16_t>{9});
    CHECK(numbers_at<"$.ids[*]", std::uint8_t>(encoded) == std::vector<std::uint8_t>{7, 8, 9});
    CHECK(numbers_at<"$.ids[1:]", std::uint8_t>(encoded) == std::vector<std::uint8_t>{8, 9});
    CHECK(numbers_at<"$.spare[*].diameter", std::uint16_t>(encoded) == std::vector<std::uint16_t>{14, 15});
    std::vector<std::uint16_t> of_the_last_car;
    auto with_an_index = cbor::schema::at_path<lot, "$.cars[{}].wheels[*].diameter">(
        encoded, [&](std::uint16_t diameter) { of_the_last_car.push_back(diameter); }, -1);
    REQUIRE(with_an_index);
    CHECK(of_the_last_car == std::vector<std::uint16_t>{19, 20, 21});
    std::vector<std::string_view> names;
    auto of_names = cbor::schema::at_path<lot, "$.names[*]">(encoded, [&](std::string_view name) { names.push_back(name); });
    REQUIRE(of_names);
    CHECK(names == std::vector<std::string_view>{"first name", "", "third"});
    std::vector<std::string> makes;
    auto of_makes = cbor::schema::at_path<lot, "$.cars[*].make">(encoded, [&](std::string_view make) { makes.emplace_back(make); });
    REQUIRE(of_makes);
    CHECK(makes == std::vector<std::string>{"alpha", "be", "gamma, the long one", "d"});
    std::vector<car> whole_cars;
    auto of_cars = cbor::schema::at_path<lot, "$.cars[*]">(encoded, [&](const car &one) { whole_cars.push_back(one); });
    REQUIRE(of_cars);
    // The one object of the leaf is filled again for each item: a car with fewer wheels after one with more
    // holds nothing of the car before it.
    CHECK(whole_cars == a_lot.cars);
    std::vector<car> into_a_vector;
    auto the_place_of_the_cars = cbor::schema::at_path<lot, "$.cars">(encoded, into_a_vector);
    REQUIRE(the_place_of_the_cars);
    CHECK(of_cars.offset == the_place_of_the_cars.offset);
    std::vector<std::uint32_t> unverified;
    auto trusted = cbor::schema::unverified_at_path<lot, "$.cars[*].cc">(encoded, [&](std::uint32_t cc) { unverified.push_back(cc); });
    REQUIRE(trusted);
    CHECK(unverified == std::vector<std::uint32_t>{1100, 2200, 3300, 4400});
}

// The declaration says: an element in which a std::optional on the way is empty, or which has no element at an
// index of the path, gives no call and no error.
TEST_CASE("an element of cbor::schema that does not hold the item gives no call")
{
    const std::vector<std::byte> encoded = encoded_lot();
    CHECK(numbers_at<"$.cars[*].seats", std::uint8_t>(encoded) == std::vector<std::uint8_t>{4, 5});
    CHECK(numbers_at<"$.cars[*].sizes[1]", std::uint16_t>(encoded) == std::vector<std::uint16_t>{2, 8});
    CHECK(numbers_at<"$.cars[*].wheels[-2].diameter", std::uint16_t>(encoded) == std::vector<std::uint16_t>{16, 20});
    // Before the first selector the element must be there.
    auto outside = cbor::schema::at_path<lot, "$.cars[{}].sizes[*]">(encoded, [](std::uint16_t) {}, 9);
    CHECK(outside.ec == cbor::errc::path_not_found);
}

// The declaration says: it checks the type of each item that it reads, and the call ends at the first error
// after the calls for the items before it. The head of the third car gets the head of an entry, which is no
// tag. The function object of the caller keeps its state. The unverified walk does not compare the head.
TEST_CASE("a wrong head in one element ends the checked walk at its place, after the calls before it")
{
    std::vector<std::byte> encoded = encoded_lot();
    car third{};
    auto of_the_third = cbor::schema::at_path<lot, "$.cars[2]">(encoded, third);
    REQUIRE(of_the_third);
    const std::vector<std::byte> an_entry = an_entry_with(0);
    const std::size_t size_of_the_head_of_an_entry = 1;
    std::ranges::copy(std::span{an_entry}.first(size_of_the_head_of_an_entry),
                      std::span{encoded}.subspan(of_the_third.offset).begin());
    counts_the_numbers counter;
    auto r = cbor::schema::at_path<lot, "$.cars[*].cc">(encoded, counter);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == of_the_third.offset);
    CHECK(counter.calls == 2);
    counts_the_numbers trusting;
    auto trusted = cbor::schema::unverified_at_path<lot, "$.cars[*].cc">(encoded, trusting);
    CHECK(trusted);
    CHECK(trusting.calls == 4);
}

// The declaration says: the walk goes forward only, and an element that starts before the end of the bytes
// that the walk has read is an error, in both modes. Here the entry of the second car gets the offset of the
// first car, so the second car would be the first car again.
TEST_CASE("an element that starts where an earlier element started is refused at its entry")
{
    const lot three_cars{{{"a", {}, {}, {}, 11}, {"b", {}, {}, {}, 22}, {"c", {}, {}, {}, 33}}, {}, {}, {}};
    std::vector<std::byte> encoded = encoded_lot(three_cars);
    std::vector<car> cars;
    car one{};
    auto of_the_cars = cbor::schema::at_path<lot, "$.cars">(encoded, cars);
    auto of_the_first = cbor::schema::at_path<lot, "$.cars[0]">(encoded, one);
    auto of_the_second = cbor::schema::at_path<lot, "$.cars[1]">(encoded, one);
    REQUIRE(of_the_cars);
    REQUIRE(of_the_first);
    REQUIRE(of_the_second);
    // The offset of an element counts from the first byte of its array. The entry of the second car is the
    // first place in the array that holds the encoding of its offset.
    const std::span<const std::byte> the_array = std::span<const std::byte>{encoded}.subspan(of_the_cars.offset);
    const std::vector<std::byte> entry = an_entry_with(static_cast<std::uint32_t>(of_the_second.offset - of_the_cars.offset));
    const std::size_t place_of_the_second_entry =
        of_the_cars.offset +
        static_cast<std::size_t>(std::ranges::distance(the_array.begin(), std::ranges::search(the_array, entry).begin()));
    std::ranges::copy(an_entry_with(static_cast<std::uint32_t>(of_the_first.offset - of_the_cars.offset)),
                      std::span{encoded}.subspan(place_of_the_second_entry).begin());
    counts_the_numbers counter;
    auto r = cbor::schema::at_path<lot, "$.cars[*].cc">(encoded, counter);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place_of_the_second_entry);
    CHECK(counter.calls == 1);
    counts_the_numbers trusting;
    auto trusted = cbor::schema::unverified_at_path<lot, "$.cars[*].cc">(encoded, trusting);
    CHECK(trusted.ec == cbor::errc::incorrect_type);
    CHECK(trusted.offset == place_of_the_second_entry);
    CHECK(trusting.calls == 1);
    // An entry that points past the end of the bytes is the end of the bytes.
    std::ranges::copy(an_entry_with(70000), std::span{encoded}.subspan(place_of_the_second_entry).begin());
    counts_the_numbers past_the_end;
    auto outside = cbor::schema::at_path<lot, "$.cars[*].cc">(encoded, past_the_end);
    CHECK(outside.ec == cbor::errc::unexpected_end);
    CHECK(past_the_end.calls == 1);
}

// The same for a member: its offset must point behind the fixed part that holds its entry. Here the entry of
// the text of the first car points at the first byte of that car and into its fixed part.
TEST_CASE("a member of an element that starts inside the fixed part of its element is refused at its entry")
{
    const lot some{{{"a", {}, {}, {}, 11}, {"b", {}, {}, {}, 22}}, {}, {}, {}};
    std::vector<std::byte> encoded = encoded_lot(some);
    car first{};
    auto of_the_first = cbor::schema::at_path<lot, "$.cars[0]">(encoded, first);
    REQUIRE(of_the_first);
    std::string_view make;
    auto of_the_make = cbor::schema::at_path<lot, "$.cars[0].make">(encoded, make);
    REQUIRE(of_the_make);
    // The offset of the text counts from the first byte of the car. Its entry is the first place in the car
    // that holds the encoding of that offset.
    const std::vector<std::byte> entry = an_entry_with(static_cast<std::uint32_t>(of_the_make.offset - of_the_first.offset));
    const std::span<const std::byte> the_car = std::span<const std::byte>{encoded}.subspan(of_the_first.offset);
    const std::size_t place_of_the_entry =
        of_the_first.offset + static_cast<std::size_t>(std::ranges::distance(the_car.begin(), std::ranges::search(the_car, entry).begin()));
    for (const std::uint32_t offset : {std::uint32_t{0}, std::uint32_t{4}}) {
        std::ranges::copy(an_entry_with(offset), std::span{encoded}.subspan(place_of_the_entry).begin());
        std::size_t calls = 0;
        auto r = cbor::schema::at_path<lot, "$.cars[*].make">(encoded, [&](std::string_view) { ++calls; });
        CHECK(r.ec == cbor::errc::incorrect_type);
        CHECK(r.offset == place_of_the_entry);
        CHECK(calls == 0);
    }
}

// An inner array that lies behind the start of the next outer element: the entry of the wheels of the first
// car points at the wheels of the second car. The walk reads those wheels as the wheels of the first car, and
// the second car then starts before the end of that read, which is refused.
TEST_CASE("an inner array behind the start of the next element makes that next element an error")
{
    const lot some{{{"a", {{1, true}}, {}, {}, 11}, {"b", {{2, true}, {3, true}}, {}, {}, 22}}, {}, {}, {}};
    std::vector<std::byte> encoded = encoded_lot(some);
    car value{};
    std::vector<wheel> wheels;
    auto of_the_first = cbor::schema::at_path<lot, "$.cars[0]">(encoded, value);
    auto of_its_wheels = cbor::schema::at_path<lot, "$.cars[0].wheels">(encoded, wheels);
    auto of_the_other_wheels = cbor::schema::at_path<lot, "$.cars[1].wheels">(encoded, wheels);
    REQUIRE(of_the_first);
    REQUIRE(of_its_wheels);
    REQUIRE(of_the_other_wheels);
    const std::vector<std::byte> entry = an_entry_with(static_cast<std::uint32_t>(of_its_wheels.offset - of_the_first.offset));
    const std::span<const std::byte> the_car = std::span<const std::byte>{encoded}.subspan(of_the_first.offset);
    const std::size_t place_of_the_entry =
        of_the_first.offset + static_cast<std::size_t>(std::ranges::distance(the_car.begin(), std::ranges::search(the_car, entry).begin()));
    std::ranges::copy(an_entry_with(static_cast<std::uint32_t>(of_the_other_wheels.offset - of_the_first.offset)),
                      std::span{encoded}.subspan(place_of_the_entry).begin());
    std::vector<std::uint16_t> got;
    auto r = cbor::schema::at_path<lot, "$.cars[*].wheels[*].diameter">(encoded, [&](std::uint16_t diameter) { got.push_back(diameter); });
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(got == std::vector<std::uint16_t>{2, 3});
}

// A count from the wire that claims more elements than the bytes hold. The unverified walk does not compare
// the head of the count, so the count of the cars can take the bytes of an entry with the greatest uint32. The
// walk gives an error and reads nothing outside of the bytes; the sanitizers of the test build watch that.
TEST_CASE("a count of the greatest uint32 ends the unverified walk with an error")
{
    const lot some{{{"a", {}, {7, 8}, {}, 11}, {"b", {}, {}, {}, 22}}, {}, {}, {}};
    std::vector<std::byte> encoded = encoded_lot(some);
    std::vector<car> cars;
    auto of_the_cars = cbor::schema::at_path<lot, "$.cars">(encoded, cars);
    REQUIRE(of_the_cars);
    const std::size_t size_of_the_first_head_of_an_array_of_dynamic_elements = 1;
    const std::size_t place_of_the_count = of_the_cars.offset + size_of_the_first_head_of_an_array_of_dynamic_elements;
    std::ranges::copy(an_entry_with(std::numeric_limits<std::uint32_t>::max()),
                      std::span{encoded}.subspan(place_of_the_count).begin());
    std::size_t calls = 0;
    auto r = cbor::schema::unverified_at_path<lot, "$.cars[*].cc">(encoded, [&](std::uint32_t) { ++calls; });
    CHECK_FALSE(r);
    auto from_the_end = cbor::schema::unverified_at_path<lot, "$.cars[-1:].sizes[*]">(encoded, [&](std::uint16_t) { ++calls; });
    CHECK_FALSE(from_the_end);
    // The checked walk refuses the head of the count.
    auto checked = cbor::schema::at_path<lot, "$.cars[*].cc">(encoded, [&](std::uint32_t) { ++calls; });
    CHECK(checked.ec == cbor::errc::incorrect_type);
    CHECK(checked.offset == of_the_cars.offset);
}

// What the function throws reaches the caller of at_path.
TEST_CASE("an exception of the function leaves the walk of cbor::schema")
{
    const std::vector<std::byte> encoded = encoded_lot();
    std::size_t calls = 0;
    const auto throws_at_the_second = [&](std::uint32_t) {
        if (++calls == 2)
            throw std::runtime_error("from the function");
    };
    CHECK_THROWS_AS(static_cast<void>(cbor::schema::at_path<lot, "$.cars[*].cc">(encoded, throws_at_the_second)),
                    std::runtime_error);
    CHECK(calls == 2);
}
