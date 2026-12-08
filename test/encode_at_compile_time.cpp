#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace
{

// The example of the owner: a text and a small number.
struct bla {
    std::string_view body;
    std::uint16_t info;
    constexpr bool operator==(const bla &) const = default;
};
constexpr bla foo{"hello world", 16};

enum class color : std::uint8_t { red, green, blue };
struct inner {
    std::int32_t delta;
    double ratio;
    constexpr bool operator==(const inner &) const = default;
};
struct other {
    bool on;
    constexpr bool operator==(const other &) const = default;
};
using label = cbor::tagged_item<2203, std::string_view>;

}
CBOR_DEFINE_TYPE_MEMBERS(inner, 2201);
CBOR_DEFINE_TYPE_MEMBERS(other, 2202);
namespace
{

// The library writes an integer of 128 bits where the compiler has one, so the value holds one only there.
#if defined(__SIZEOF_INT128__)
__extension__ typedef unsigned __int128 unsigned_128;
#endif

constexpr std::array<std::uint32_t, 3> three_numbers{1, 70000, 4000000000};
struct every_kind {
    std::uint64_t large;
    std::int64_t negative;
    double a_half_fits;
    float narrow;
    bool flag;
    std::nullptr_t nothing;
    color paint;
    std::string_view text;
    std::array<std::uint16_t, 3> typed;
    std::array<std::string_view, 2> items;
    std::span<const std::uint32_t> viewed;
    std::optional<std::int8_t> absent;
    std::optional<std::int8_t> present;
    inner nested;
    std::variant<inner, other> choice;
    label tagged;
    std::chrono::sys_seconds at;
    std::chrono::year_month_day day;
    std::chrono::sys_time<std::chrono::nanoseconds> fine;
    std::chrono::milliseconds lap;
#if defined(__SIZEOF_INT128__)
    unsigned_128 wide;
#endif
};
constexpr every_kind all{
    18446744073709551615U, -70000, 1.5, 100000.0F, true, nullptr, color::blue, "text",
    {1, 2, 65535}, {"a", "bc"}, three_numbers, std::nullopt, std::int8_t{-3}, inner{-1, 0.1}, other{true}, label{"lbl"},
    std::chrono::sys_seconds{std::chrono::seconds{1363896240}},
    std::chrono::year{1980} / std::chrono::month{12} / std::chrono::day{8},
    std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::nanoseconds{-1}}, std::chrono::milliseconds{-2500},
#if defined(__SIZEOF_INT128__)
    static_cast<unsigned_128>(1) << 64
#endif
};

template <class T> constexpr std::vector<std::byte> written_by_encode(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The declaration says: the bytes that `encode` writes for the value. The compiler compares them, for the example
// of the owner and for one value of each kind of type that a constexpr variable holds.
static_assert(std::ranges::equal(cbor::structs::encode<foo>(), written_by_encode(foo)));
static_assert(std::ranges::equal(cbor::structs::encode<all>(), written_by_encode(all)));
// A member and an element of a constexpr variable are objects that the declaration names too.
static_assert(std::ranges::equal(cbor::structs::encode<all.nested>(), written_by_encode(all.nested)));
static_assert(std::ranges::equal(cbor::structs::encode<three_numbers>(), written_by_encode(three_numbers)));

// The declaration says: a std::array of exactly the bytes of the item. RFC 8949: a map of two pairs is one byte,
// each key of four characters is five bytes, the text of eleven characters is twelve bytes and 16 is one byte.
constexpr std::size_t bytes_of_the_example = 1 + 5 + 12 + 5 + 1;
static_assert(cbor::structs::encode<foo>().size() == bytes_of_the_example);

// Every decoder reads the item: this library reads the value back from it, at compile time. The value is a
// struct of numbers, because a std::string_view over bytes of std::byte is made by a cast that no constant
// expression allows. g++-16 does not take the address of the array of a variable template as known in a constant
// expression, so the compiler reads a copy of the array here; at run time a program reads the array itself, as
// the test below does.
static_assert([] {
    const auto item = cbor::structs::encode<all.nested>();
    inner back{};
    auto r = cbor::structs::decode(item, back);
    return r && r.offset == item.size() && back == all.nested;
}());

}

// The compiler made the item through the branches of the writers that run in a constant expression, and a program
// writes through the branches of run time. The two must give the same bytes, or a peer would read two values.
TEST_CASE("the item that the compiler made has the bytes that encode writes at run time")
{
    CHECK(std::ranges::equal(cbor::structs::encode<foo>(), written_by_encode(foo)));
    CHECK(std::ranges::equal(cbor::structs::encode<all>(), written_by_encode(all)));
    static constexpr std::array<double, 4> numbers{1.5, -0.0, 3.14, 1e300};
    CHECK(std::ranges::equal(cbor::structs::encode<numbers>(), written_by_encode(numbers)));
    bla back{};
    auto r = cbor::structs::decode(cbor::structs::encode<foo>(), back);
    REQUIRE(r);
    CHECK(r.offset == cbor::structs::encode<foo>().size());
    CHECK(back == foo);
    inner nested{};
    REQUIRE(cbor::structs::decode(cbor::structs::encode<all.nested>(), nested));
    CHECK(nested == all.nested);
}
