#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

enum class kind : std::uint16_t { plain = 1, other = 65535 };

// Every kind of member that a struct of numbers has, with padding between the members. A function that takes
// such a struct as a value gets it filled in one piece where the compiler has reflection, and member by
// member everywhere else; both must give the same value.
struct reading {
    std::uint8_t a;
    std::int8_t b;
    std::uint16_t c;
    std::int16_t d;
    std::uint32_t e;
    std::int32_t f;
    std::uint64_t g;
    std::int64_t h;
    float i;
    double j;
    bool k;
    kind l;
    bool m;
};

// Three structs beside the case: one of 24 bytes and one with a text are filled member by member also where
// the function takes them as a value, and one of exactly 64 bytes is two vectors of four words.
struct small {
    std::uint64_t a;
    std::int32_t b;
    double c;
    bool operator==(const small &) const = default;
};
struct named {
    std::string name;
    std::uint64_t a, b, c, d;
    bool operator==(const named &) const = default;
};
struct of_eight_words {
    std::uint64_t a;
    std::int64_t b;
    double c;
    std::uint32_t d;
    std::int16_t e;
    bool f;
    std::uint64_t g, h, i, j;
    bool operator==(const of_eight_words &) const = default;
};
struct holds_the_others {
    std::vector<small> smalls;
    std::vector<named> nameds;
    std::vector<of_eight_words> wides;
};

struct holds_readings {
    std::vector<reading> many;
    std::array<reading, 2> two;
};

template <class T> constexpr T least = std::numeric_limits<T>::min();
template <class T> constexpr T greatest = std::numeric_limits<T>::max();

}
CBOR_DEFINE_TYPE_MEMBERS(reading, 3101);
CBOR_DEFINE_TYPE_MEMBERS(small, 3103);
CBOR_DEFINE_TYPE_MEMBERS(named, 3104);
CBOR_DEFINE_TYPE_MEMBERS(of_eight_words, 3105);
CBOR_DEFINE_TYPE_MEMBERS(holds_the_others, 3106);
CBOR_DEFINE_TYPE_MEMBERS(holds_readings, 3102);
namespace
{

holds_readings some_readings()
{
    const reading of_the_bounds{greatest<std::uint8_t>, least<std::int8_t>, greatest<std::uint16_t>, least<std::int16_t>,
                                greatest<std::uint32_t>, least<std::int32_t>, greatest<std::uint64_t>, least<std::int64_t>,
                                -0.0F, std::numeric_limits<double>::infinity(), true, kind::other, false};
    const reading small{1, -1, 2, -2, 3, -3, 4, -4, 1.5F, -2.25, false, kind::plain, true};
    const reading of_the_other_bounds{0, greatest<std::int8_t>, 0, greatest<std::int16_t>, 0, greatest<std::int32_t>, 0,
                                      greatest<std::int64_t>, std::numeric_limits<float>::quiet_NaN(),
                                      std::numeric_limits<double>::denorm_min(), true, kind::plain, true};
    return {{of_the_bounds, small, of_the_other_bounds, small}, {small, of_the_bounds}};
}

// The bytes of a value as cbor::schema writes them; two values with the same bytes are the same value, also
// where a member is a NaN.
std::vector<std::byte> bytes_of(const reading &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

struct outcome {
    cbor::errc ec;
    std::size_t offset;
    std::vector<std::vector<std::byte>> items;
    bool operator==(const outcome &) const = default;
};

template <cbor::path_expression path, bool is_checked> outcome of_a_walk_by_value(std::span<const std::byte> encoded)
{
    outcome found{};
    const auto take = [&](reading item) { found.items.push_back(bytes_of(item)); };
    auto r = is_checked ? cbor::schema::at_path<holds_readings, path>(encoded, take)
                        : cbor::schema::unverified_at_path<holds_readings, path>(encoded, take);
    found.ec = r.ec;
    found.offset = r.offset;
    return found;
}

template <cbor::path_expression path, bool is_checked> outcome of_a_walk_by_reference(std::span<const std::byte> encoded)
{
    outcome found{};
    const auto take = [&](const reading &item) { found.items.push_back(bytes_of(item)); };
    auto r = is_checked ? cbor::schema::at_path<holds_readings, path>(encoded, take)
                        : cbor::schema::unverified_at_path<holds_readings, path>(encoded, take);
    found.ec = r.ec;
    found.offset = r.offset;
    return found;
}

}

// The declaration of at_path says: the function is called once for each item, with the item. Whether the
// function takes the item as a value or as a reference must not change what it is given.
TEST_CASE("a walk gives the same items to a function that takes its item as a value and to one that takes a reference")
{
    const holds_readings value = some_readings();
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);

    const outcome many = of_a_walk_by_value<"$.many[*]", true>(encoded);
    REQUIRE(many.ec == cbor::errc{});
    REQUIRE(many.items.size() == value.many.size());
    for (std::size_t i = 0; i < value.many.size(); ++i)
        CHECK(many.items[i] == bytes_of(value.many[i]));
    CHECK(many == of_a_walk_by_reference<"$.many[*]", true>(encoded));
    CHECK(of_a_walk_by_value<"$.many[*]", false>(encoded) == of_a_walk_by_reference<"$.many[*]", false>(encoded));

    const outcome two = of_a_walk_by_value<"$.two[*]", true>(encoded);
    REQUIRE(two.items.size() == value.two.size());
    CHECK(two.items[0] == bytes_of(value.two[0]));
    CHECK(two.items[1] == bytes_of(value.two[1]));
    CHECK(two == of_a_walk_by_reference<"$.two[*]", true>(encoded));
    CHECK(of_a_walk_by_value<"$.many[1:3]", false>(encoded) == of_a_walk_by_reference<"$.many[1:3]", false>(encoded));
}

// A message that ends early or that holds a wrong byte must end both walks with the same error at the same
// place after the same calls. Every cut and every change of one byte of the message is tried in both modes.
TEST_CASE("a walk by value and a walk by reference end alike for every cut and every changed byte")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, some_readings());
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        const std::span<const std::byte> cut = std::span{encoded}.first(kept);
        CHECK(of_a_walk_by_value<"$.many[*]", true>(cut) == of_a_walk_by_reference<"$.many[*]", true>(cut));
        CHECK(of_a_walk_by_value<"$.many[*]", false>(cut) == of_a_walk_by_reference<"$.many[*]", false>(cut));
    }
    const std::byte every_bit{0xff};
    for (std::size_t at = 0; at < encoded.size(); ++at) {
        std::vector<std::byte> changed = encoded;
        changed[at] ^= every_bit;
        CHECK(of_a_walk_by_value<"$.many[*]", true>(changed) == of_a_walk_by_reference<"$.many[*]", true>(changed));
        CHECK(of_a_walk_by_value<"$.many[*]", false>(changed) == of_a_walk_by_reference<"$.many[*]", false>(changed));
        CHECK(of_a_walk_by_value<"$.two[*]", false>(changed) == of_a_walk_by_reference<"$.two[*]", false>(changed));
    }
}

namespace
{
std::size_t calls_of_the_function = 0;
void count_a_wide_item(of_eight_words item)
{
    calls_of_the_function += item.f ? 1 : 0;
}
}

// The form in one piece exists for one kind of struct. Every other struct, and every other kind of function,
// must be given the same items as before.
TEST_CASE("a walk by value gives each item also for a struct outside the case and for every kind of function")
{
    const holds_the_others value{{{1, -2, 3.5}, {greatest<std::uint64_t>, least<std::int32_t>, -0.5}},
                                 {{"first", 1, 2, 3, 4}, {"", 5, 6, 7, 8}},
                                 {{1, least<std::int64_t>, 2.5, 3, -4, true, 5, 6, 7, greatest<std::uint64_t>},
                                  {8, -9, -1.25, 10, 11, true, 12, 13, 14, 15}}};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);

    std::vector<small> smalls;
    auto a = cbor::schema::at_path<holds_the_others, "$.smalls[*]">(encoded, [&](small item) { smalls.push_back(item); });
    CHECK(a);
    CHECK(smalls == value.smalls);

    std::vector<named> nameds;
    auto b = cbor::schema::at_path<holds_the_others, "$.nameds[*]">(encoded, [&](named item) { nameds.push_back(item); });
    CHECK(b);
    CHECK(nameds == value.nameds);

    std::vector<of_eight_words> by_value, by_a_generic_function, trusted;
    auto c = cbor::schema::at_path<holds_the_others, "$.wides[*]">(encoded, [&](of_eight_words item) { by_value.push_back(item); });
    auto d = cbor::schema::at_path<holds_the_others, "$.wides[*]">(
        encoded, [&](const auto &item) { by_a_generic_function.push_back(item); });
    auto e = cbor::schema::unverified_at_path<holds_the_others, "$.wides[*]">(
        encoded, [&](of_eight_words item) { trusted.push_back(item); });
    CHECK(c);
    CHECK(d);
    CHECK(e);
    CHECK(by_value == value.wides);
    CHECK(by_a_generic_function == value.wides);
    CHECK(trusted == value.wides);

    calls_of_the_function = 0;
    auto f = cbor::schema::at_path<holds_the_others, "$.wides[*]">(encoded, count_a_wide_item);
    CHECK(f);
    CHECK(calls_of_the_function == value.wides.size());
}
