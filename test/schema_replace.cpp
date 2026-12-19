#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

enum class color : std::uint8_t { red, green, blue };

struct engine {
    std::uint32_t cc;
    bool turbo;
    bool operator==(const engine &) const = default;
};
struct car {
    std::uint16_t id;
    std::int64_t stamp;
    double price;
    color paint;
    engine motor;
    std::array<engine, 2> spare;
    std::chrono::sys_seconds built;
    std::chrono::year_month_day sold;
    cbor::tagged_item<std::uint8_t, 3403> code;
    bool operator==(const car &) const = default;
};
// A struct of dynamic size: fixed members stand before and after the texts in the declaration, and the last
// fixed member stands right before the jump table on the wire.
struct named_car {
    std::uint16_t id;
    std::string make;
    engine motor;
    std::vector<std::uint16_t> sizes;
    std::uint32_t weight;
    bool operator==(const named_car &) const = default;
};
// The same tag and count of items as engine, with another type at the place of cc.
struct other_engine {
    float cc;
    bool turbo;
};

using std::chrono::year;
using std::chrono::month;
using std::chrono::day;

}
CBOR_DEFINE_TYPE(engine, 3401);
CBOR_DEFINE_TYPE(car, 3402);
CBOR_DEFINE_TYPE(named_car, 3404);
CBOR_DEFINE_TYPE(other_engine, 3401);
namespace
{

const car a_car{7, -9, 1.5, color::green, {1600, true}, {{{900, false}, {1100, true}}},
                std::chrono::sys_seconds{std::chrono::seconds{1700000000}}, year{2020} / month{2} / day{29}, {5}};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

// The compiler overwrites a member at compile time: the bytes are then the encoding of the changed struct, and
// every cut inside the struct is an error that writes nothing.
constexpr bool a_member_is_overwritten_and_a_cut_writes_nothing()
{
    const engine before{1600, false};
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, before);
    auto r = cbor::schema::replace_at_path<"$.cc", engine>(bytes, std::uint32_t{2000});
    std::vector<std::byte> wanted;
    cbor::schema::encode(wanted, engine{2000, false});
    if (!r || bytes != wanted)
        return false;
    for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
        std::vector<std::byte> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(kept));
        const std::vector<std::byte> as_it_was = cut;
        auto of_the_cut = cbor::schema::replace_at_path<"$.turbo", engine>(cut, true);
        if (of_the_cut || of_the_cut.ec != cbor::errc::unexpected_end || of_the_cut.offset != kept || cut != as_it_was)
            return false;
    }
    return true;
}
static_assert(a_member_is_overwritten_and_a_cut_writes_nothing());

// Overwrites the member of the path with `member` in the bytes of `from` and of a second struct behind it, and
// says whether the bytes are then the encoding of `wanted` followed by the second struct, unchanged.
template <cbor::path_expression path, class T, class V> bool overwrites(const T &from, const V &member, const T &wanted)
{
    std::vector<std::byte> bytes = encoded(from);
    const std::size_t size_of_one = bytes.size();
    bytes.append_range(encoded(from));
    const std::size_t capacity = bytes.capacity();
    auto r = cbor::schema::replace_at_path<path, T>(bytes, member);
    std::vector<std::byte> expected = encoded(wanted);
    expected.append_range(encoded(from));
    V read{};
    auto of_the_member = cbor::schema::at_path<path, T>(bytes, read);
    return r && of_the_member && r.offset == of_the_member.offset && bytes == expected &&
           bytes.size() == 2 * size_of_one && bytes.capacity() == capacity;
}

}

// The declaration says: the member that the path names is overwritten where the bytes stand, no other byte
// changes, the bytes keep their size, and the offset of the result is the place of the member. Each kind of
// member of a fixed size is overwritten here, and a second struct stands behind the first in the same bytes.
TEST_CASE("replace_at_path overwrites each kind of member of a fixed size and changes no other byte")
{
    car wanted = a_car;
    wanted.id = 65535;
    CHECK(overwrites<"$.id">(a_car, std::uint16_t{65535}, wanted));
    wanted = a_car;
    wanted.stamp = 12;
    // A signed number that goes from negative to not negative changes its head too.
    CHECK(overwrites<"$.stamp">(a_car, std::int64_t{12}, wanted));
    wanted = a_car;
    wanted.price = -0.25;
    CHECK(overwrites<"$.price">(a_car, -0.25, wanted));
    wanted = a_car;
    wanted.paint = color::blue;
    CHECK(overwrites<"$.paint">(a_car, color::blue, wanted));
    wanted = a_car;
    wanted.motor = {2000, false};
    CHECK(overwrites<"$.motor">(a_car, engine{2000, false}, wanted));
    wanted = a_car;
    wanted.motor.turbo = false;
    CHECK(overwrites<"$.motor.turbo">(a_car, false, wanted));
    wanted = a_car;
    wanted.spare[1].cc = 1;
    CHECK(overwrites<"$.spare[1].cc">(a_car, std::uint32_t{1}, wanted));
    wanted = a_car;
    wanted.spare[0] = {3, true};
    CHECK(overwrites<"$.spare[-2]">(a_car, engine{3, true}, wanted));
    wanted = a_car;
    wanted.built = std::chrono::sys_seconds{std::chrono::seconds{-5}};
    CHECK(overwrites<"$.built">(a_car, std::chrono::sys_seconds{std::chrono::seconds{-5}}, wanted));
    wanted = a_car;
    wanted.sold = year{1999} / month{12} / day{31};
    CHECK(overwrites<"$.sold">(a_car, year{1999} / month{12} / day{31}, wanted));
    wanted = a_car;
    wanted.code = {200};
    CHECK(overwrites<"$.code">(a_car, cbor::tagged_item<std::uint8_t, 3403>{200}, wanted));
}

// A struct of dynamic size: its members of a fixed size are overwritten, and the jump table, the texts and the
// arrays behind them stay as they are.
TEST_CASE("replace_at_path overwrites a fixed member of a struct that holds a text and an array")
{
    const named_car before{3, "a make of some length", {1600, true}, {1, 2, 3}, 1200};
    named_car wanted = before;
    wanted.id = 4;
    CHECK(overwrites<"$.id">(before, std::uint16_t{4}, wanted));
    wanted = before;
    wanted.motor.cc = 5;
    CHECK(overwrites<"$.motor.cc">(before, std::uint32_t{5}, wanted));
    wanted = before;
    wanted.weight = 9;
    CHECK(overwrites<"$.weight">(before, std::uint32_t{9}, wanted));
}

// The declaration says: it checks that the fixed part lies inside the bytes and the heads on the way and of the
// member, and after an error nothing was written.
TEST_CASE("replace_at_path refuses a cut, another struct and another head, and writes nothing then")
{
    const std::vector<std::byte> good = encoded(a_car);
    for (std::size_t kept = 0; kept < good.size(); ++kept) {
        std::vector<std::byte> cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(kept));
        const std::vector<std::byte> as_it_was = cut;
        auto r = cbor::schema::replace_at_path<"$.id", car>(cut, std::uint16_t{1});
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == kept);
        CHECK(cut == as_it_was);
    }
    std::vector<std::byte> empty;
    auto of_nothing = cbor::schema::replace_at_path<"$.id", car>(empty, std::uint16_t{1});
    CHECK(of_nothing.ec == cbor::errc::unexpected_end);
    CHECK(empty.empty());

    // The bytes of a struct with another tag: the first wrong head is the tag at the start.
    std::vector<std::byte> of_an_engine = encoded(engine{1, true});
    of_an_engine.resize(good.size());
    const std::vector<std::byte> the_engine_as_it_was = of_an_engine;
    auto another_struct = cbor::schema::replace_at_path<"$.id", car>(of_an_engine, std::uint16_t{1});
    CHECK(another_struct.ec == cbor::errc::incorrect_type);
    CHECK(another_struct.offset == 0);
    CHECK(of_an_engine == the_engine_as_it_was);

    // The same tag and count, and a float where the path names a uint32: the wrong head is the one of the member.
    std::vector<std::byte> with_a_float = encoded(other_engine{1.5F, true});
    const std::vector<std::byte> the_float_as_it_was = with_a_float;
    std::uint32_t cc = 0;
    auto place_of_the_member = cbor::schema::at_path<"$.cc", engine>(encoded(engine{1, true}), cc);
    REQUIRE(place_of_the_member);
    auto another_member = cbor::schema::replace_at_path<"$.cc", engine>(with_a_float, std::uint32_t{7});
    CHECK(another_member.ec == cbor::errc::incorrect_type);
    CHECK(another_member.offset == place_of_the_member.offset);
    CHECK(with_a_float == the_float_as_it_was);

    // A wrong head of a struct on the way: the nested struct of the car gets the first byte of a number.
    std::vector<std::byte> with_a_wrong_motor = good;
    engine motor{};
    std::uint16_t id = 0;
    auto of_the_motor = cbor::schema::at_path<"$.motor", car>(good, motor);
    auto of_the_id = cbor::schema::at_path<"$.id", car>(good, id);
    REQUIRE(of_the_motor);
    REQUIRE(of_the_id);
    with_a_wrong_motor[of_the_motor.offset] = good[of_the_id.offset];
    const std::vector<std::byte> the_car_as_it_was = with_a_wrong_motor;
    auto on_the_way = cbor::schema::replace_at_path<"$.motor.turbo", car>(with_a_wrong_motor, false);
    CHECK(on_the_way.ec == cbor::errc::incorrect_type);
    CHECK(on_the_way.offset == of_the_motor.offset);
    CHECK(with_a_wrong_motor == the_car_as_it_was);
    // The call does not check the other members: the member before the wrong struct is still overwritten.
    auto before_the_wrong_one = cbor::schema::replace_at_path<"$.id", car>(with_a_wrong_motor, std::uint16_t{2});
    CHECK(before_the_wrong_one);
}

// The declaration says: it checks the heads of each struct and std::array on the way, and after an error
// nothing was written. The tag of the motor stays, and the head of the array behind that tag gets the first
// byte of a number. The head of the std::array of spare engines gets the same byte. The tag number of an
// engine needs two bytes after the initial byte (RFC 8949, section 3).
TEST_CASE("replace_at_path refuses another array head of a struct and of a std::array on the way")
{
    constexpr std::size_t size_of_the_tag_head_of_an_engine = 3;
    const std::vector<std::byte> good = encoded(a_car);
    engine motor{};
    std::array<engine, 2> spare{};
    std::uint16_t id = 0;
    auto of_the_motor = cbor::schema::at_path<"$.motor", car>(good, motor);
    auto of_the_spare = cbor::schema::at_path<"$.spare", car>(good, spare);
    auto of_the_id = cbor::schema::at_path<"$.id", car>(good, id);
    REQUIRE(of_the_motor);
    REQUIRE(of_the_spare);
    REQUIRE(of_the_id);

    std::vector<std::byte> with_a_wrong_array_of_the_motor = good;
    const std::size_t place_of_the_array = of_the_motor.offset + size_of_the_tag_head_of_an_engine;
    with_a_wrong_array_of_the_motor[place_of_the_array] = good[of_the_id.offset];
    const std::vector<std::byte> the_motor_as_it_was = with_a_wrong_array_of_the_motor;
    auto in_the_motor = cbor::schema::replace_at_path<"$.motor.turbo", car>(with_a_wrong_array_of_the_motor, false);
    CHECK(in_the_motor.ec == cbor::errc::incorrect_type);
    CHECK(in_the_motor.offset == place_of_the_array);
    CHECK(with_a_wrong_array_of_the_motor == the_motor_as_it_was);

    std::vector<std::byte> with_a_wrong_spare = good;
    with_a_wrong_spare[of_the_spare.offset] = good[of_the_id.offset];
    const std::vector<std::byte> the_spare_as_it_was = with_a_wrong_spare;
    auto in_the_spare = cbor::schema::replace_at_path<"$.spare[1].cc", car>(with_a_wrong_spare, std::uint32_t{1});
    CHECK(in_the_spare.ec == cbor::errc::incorrect_type);
    CHECK(in_the_spare.offset == of_the_spare.offset);
    CHECK(with_a_wrong_spare == the_spare_as_it_was);
}

// The declaration says: it throws for a date that is no date of the calendar, and then nothing was written.
TEST_CASE("replace_at_path throws for a date that is no date and writes nothing")
{
    std::vector<std::byte> bytes = encoded(a_car);
    const std::vector<std::byte> as_they_were = bytes;
    CHECK_THROWS_AS(static_cast<void>(cbor::schema::replace_at_path<"$.sold", car>(bytes, year{2021} / month{2} / day{30})),
                    std::invalid_argument);
    CHECK(bytes == as_they_were);
}

// Bytes are char, unsigned char or std::byte, in a std::span and in a std::vector.
TEST_CASE_TEMPLATE("replace_at_path writes into bytes of each byte type", Byte, char, unsigned char, std::byte)
{
    std::vector<Byte> bytes;
    cbor::schema::encode(bytes, engine{1600, false});
    auto in_a_vector = cbor::schema::replace_at_path<"$.turbo", engine>(bytes, true);
    REQUIRE(in_a_vector);
    auto in_a_span = cbor::schema::replace_at_path<"$.cc", engine>(std::span{bytes}, std::uint32_t{2000});
    REQUIRE(in_a_span);
    engine read{};
    auto r = cbor::schema::decode(bytes, read);
    REQUIRE(r);
    CHECK(read == engine{2000, true});
}
