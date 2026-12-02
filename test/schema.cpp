#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace
{

struct inner {
    std::uint16_t a;
    std::int8_t b;
    bool c;
    constexpr bool operator==(const inner &) const = default;
};

struct outer {
    std::uint32_t id;
    inner in;
    double price;
    std::int64_t big;
    float ratio;
    std::uint8_t small;
    constexpr bool operator==(const outer &) const = default;
};

constexpr outer one_value{70000, {65535, -128, true}, 1.5, std::numeric_limits<std::int64_t>::min(), -0.25F, 255};

// The compiler runs a round trip of a nested struct in both modes, and a read of every cut of its bytes. A
// read outside the bytes is not a constant expression, so the static_assert is a proof for this input.
constexpr bool a_struct_comes_back_and_every_cut_fails_in_both_modes()
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    outer checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::decode_trusted(encoded, trusted);
    if (!first || !second || checked != one_value || trusted != one_value || first.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        outer a = one_value, b = one_value;
        auto cut = cbor::schema::decode(std::span{encoded}.first(kept), a);
        auto cut_trusted = cbor::schema::decode_trusted(std::span{encoded}.first(kept), b);
        if (cut || cut.ec != cbor::errc::unexpected_end || cut.offset != kept || a != outer{} || cut_trusted ||
            cut_trusted.ec != cbor::errc::unexpected_end || b != outer{})
            return false;
    }
    return true;
}
static_assert(a_struct_comes_back_and_every_cut_fails_in_both_modes());

template <class T> struct one_member {
    T value;
};

template <class T> constexpr bool the_value_comes_back(T value)
{
    std::vector<char> encoded;
    cbor::schema::encode(encoded, one_member<T>{value});
    one_member<T> checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::decode_trusted(encoded, trusted);
    const auto bits = [](T of) { return std::bit_cast<std::array<std::byte, sizeof(T)>>(of); };
    return first && second && bits(checked.value) == bits(value) && bits(trusted.value) == bits(value) &&
           encoded.size() == 2 + sizeof(T) - (std::same_as<T, bool> ? 1 : 0);
}

template <class T> constexpr bool the_bounds_of_the_type_come_back()
{
    return the_value_comes_back(std::numeric_limits<T>::min()) && the_value_comes_back(std::numeric_limits<T>::max()) &&
           the_value_comes_back(T{0}) && (std::is_unsigned_v<T> || the_value_comes_back(static_cast<T>(-1)));
}
static_assert(the_bounds_of_the_type_come_back<std::uint8_t>() && the_bounds_of_the_type_come_back<std::int8_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint16_t>() && the_bounds_of_the_type_come_back<std::int16_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint32_t>() && the_bounds_of_the_type_come_back<std::int32_t>());
static_assert(the_bounds_of_the_type_come_back<std::uint64_t>() && the_bounds_of_the_type_come_back<std::int64_t>());
static_assert(the_value_comes_back(true) && the_value_comes_back(false));
static_assert(the_value_comes_back(-0.0) && the_value_comes_back(std::numeric_limits<double>::infinity()) &&
              the_value_comes_back(-std::numeric_limits<float>::infinity()));

struct nothing {
    constexpr bool operator==(const nothing &) const = default;
};

// A head of an array holds its count in one byte up to 23 members and in two bytes from 24, so these two
// structs stand on the two sides of the place where every offset moves by one.
struct with_23 {
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    constexpr bool operator==(const with_23 &) const = default;
};
struct with_24 {
    std::uint8_t m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13, m14, m15, m16, m17, m18, m19, m20,
        m21, m22, m23;
    bool last;
    constexpr bool operator==(const with_24 &) const = default;
};
struct around_the_border {
    with_23 before;
    with_24 after;
    std::int16_t end;
    constexpr bool operator==(const around_the_border &) const = default;
};

struct holds_a_uint32 {
    std::uint32_t value;
    std::uint8_t after;
};
struct holds_a_float {
    float value;
    std::uint8_t after;
};
struct holds_a_uint8 {
    std::uint8_t value;
};
struct holds_an_int8 {
    std::int8_t value;
};

}

TEST_CASE("a struct with no member, with 23 and with 24 members comes back")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, nothing{});
    CHECK(encoded.size() == 1);
    nothing none{};
    auto empty = cbor::schema::decode(encoded, none);
    CHECK(empty);

    around_the_border value{};
    value.before.m23 = 23;
    value.after.m01 = 1;
    value.after.last = true;
    value.end = -2;
    encoded.clear();
    cbor::schema::encode(encoded, value);
    // The outer head, 23 members of two bytes with a head of one byte, 23 of two bytes and a bool with a head of
    // two bytes, and an int16.
    CHECK(encoded.size() == 1 + (1 + 23 * 2) + (2 + 23 * 2 + 1) + 3);
    around_the_border back{};
    auto r = cbor::schema::decode(encoded, back);
    CHECK(r);
    CHECK(back == value);
}

// The declaration says what each mode does with a member of another type and with a number that the type does
// not hold. The wrong bytes come from the encode of a second struct of the same size, so the test holds no byte.
TEST_CASE("the checked mode refuses a wrong type and a number that does not fit, and the trusted mode gives a value")
{
    SUBCASE("a float where a uint32 stands")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_float{1.5F, 7});
        holds_a_uint32 value{9, 9};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::incorrect_type);
        // The head of the array is one byte, so the member stands at the second byte.
        CHECK(checked.offset == 1);
        CHECK(value.value == 0);
        CHECK(value.after == 0);
        auto trusted = cbor::schema::decode_trusted(encoded, value);
        CHECK(trusted);
        CHECK(value.value == std::bit_cast<std::uint32_t>(1.5F));
        CHECK(value.after == 7);
    }
    SUBCASE("128 where an int8 stands")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_uint8{128});
        holds_an_int8 value{1};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::value_out_of_range);
        CHECK(checked.offset == 1);
        CHECK(value.value == 0);
        auto trusted = cbor::schema::decode_trusted(encoded, value);
        CHECK(trusted);
    }
    SUBCASE("a struct with another count of members")
    {
        std::vector<std::byte> encoded;
        cbor::schema::encode(encoded, holds_a_uint8{5});
        encoded.resize(encoded.size() + 8);
        holds_a_uint32 value{9, 9};
        auto checked = cbor::schema::decode(encoded, value);
        CHECK_FALSE(checked);
        CHECK(checked.ec == cbor::errc::incorrect_type);
        CHECK(checked.offset == 0);
    }
}

// A decode reads the first item and no byte after it, so a row of items can be read one after the other.
TEST_CASE("decode reads the item at the start and says where it ends")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    const std::size_t size_of_one = encoded.size();
    cbor::schema::encode(encoded, outer{});
    outer first{}, second = one_value;
    auto a = cbor::schema::decode(encoded, first);
    REQUIRE(a);
    CHECK(a.offset == size_of_one);
    auto b = cbor::schema::decode(std::span{encoded}.subspan(a.offset), second);
    CHECK(b);
    CHECK(first == one_value);
    CHECK(second == outer{});

    std::array<std::byte, 4> too_small{};
    auto refused = cbor::schema::encode(std::span{too_small}, one_value);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::output_too_small);
}

// A NaN keeps its sign and its payload, because the read and the write take its bits.
TEST_CASE("a NaN keeps its bits")
{
    const std::uint64_t nan_with_a_payload =
        std::bit_cast<std::uint64_t>(-std::numeric_limits<double>::quiet_NaN()) | std::uint64_t{5};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_member<double>{std::bit_cast<double>(nan_with_a_payload)});
    one_member<double> back{};
    auto r = cbor::schema::decode(encoded, back);
    CHECK(r);
    CHECK(std::bit_cast<std::uint64_t>(back.value) == nan_with_a_payload);
}

// What cbor::schema writes is plain CBOR: the reader of this library for any CBOR finds each member by its place
// in the arrays.
TEST_CASE("a path reads each member of what cbor::schema wrote")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, one_value);
    std::uint32_t id = 0;
    std::int8_t b = 0;
    bool c = false;
    double price = 0;
    std::int64_t big = 0;
    auto first = cbor::path_at<"$[0]">(encoded, id);
    auto nested = cbor::path_at<"$[1][1]">(encoded, b);
    auto flag = cbor::path_at<"$[1][2]">(encoded, c);
    auto number = cbor::path_at<"$[2]">(encoded, price);
    auto least = cbor::path_at<"$[3]">(encoded, big);
    CHECK(first);
    CHECK(nested);
    CHECK(flag);
    CHECK(number);
    CHECK(least);
    CHECK(id == one_value.id);
    CHECK(b == one_value.in.b);
    CHECK(c);
    CHECK(price == one_value.price);
    CHECK(big == one_value.big);
}
