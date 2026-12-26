// Two properties of encode that its bytes do not show: a std::vector stays as it was when its allocator
// throws, and the compiler makes the item of a constant.
#include "ways.hpp"

#include <chrono>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace
{

// Gives memory a counted number of times and then throws. A program with a bound on its memory has such an
// allocator.
template <class T> struct allocator_that_stops {
    using value_type = T;
    std::size_t *allocations_left;
    explicit allocator_that_stops(std::size_t &left) noexcept : allocations_left{&left} {}
    template <class U>
    allocator_that_stops(const allocator_that_stops<U> &other) noexcept
        : allocations_left{other.allocations_left}
    {
    }
    T *allocate(std::size_t count)
    {
        if (*allocations_left == 0)
            throw std::bad_alloc{};
        --*allocations_left;
        return std::allocator<T>{}.allocate(count);
    }
    void deallocate(T *memory, std::size_t count) noexcept { std::allocator<T>{}.deallocate(memory, count); }
    bool operator==(const allocator_that_stops &) const noexcept = default;
};

struct report {
    std::uint32_t id;
    std::vector<std::string> lines;
};
struct inner {
    std::int32_t delta;
    double ratio;
    constexpr bool operator==(const inner &) const = default;
};
struct other {
    bool on;
    constexpr bool operator==(const other &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(report, 2401);
CBOR_DEFINE_TYPE(inner, 2402);
CBOR_DEFINE_TYPE(other, 2403);
namespace
{

// Allows no allocation, then one, and so on, until the encode ends. Gives the count that was not enough.
template <class Encode> std::size_t allocations_of(Encode encode)
{
    for (std::size_t allowed = 0;; ++allowed) {
        std::size_t left = 2;
        std::vector<std::byte, allocator_that_stops<std::byte>> destination{
            allocator_that_stops<std::byte>{left}};
        cbor::structs::encode(destination, std::uint8_t{7});
        const auto before = destination;
        left = allowed;
        try {
            encode(destination);
            return allowed;
        } catch (const std::bad_alloc &) {
            CHECK(destination == before);
        }
    }
}

enum class color : std::uint8_t { red, green, blue };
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
    std::optional<std::int8_t> absent, present;
    inner nested;
    std::variant<inner, other> choice;
    cbor::tagged_item<std::string_view, 2203> tagged;
    std::chrono::sys_seconds at;
    std::chrono::year_month_day day;
    std::chrono::sys_time<std::chrono::nanoseconds> fine;
    std::chrono::milliseconds lap;
};
constexpr every_kind all{std::numeric_limits<std::uint64_t>::max(),
                         -70000,
                         1.5,
                         100000.0F,
                         true,
                         nullptr,
                         color::blue,
                         "text",
                         {1, 2, 65535},
                         {"a", "bc"},
                         three_numbers,
                         std::nullopt,
                         std::int8_t{-3},
                         {-1, 0.1},
                         other{true},
                         {"label"},
                         std::chrono::sys_seconds{std::chrono::seconds{1363896240}},
                         std::chrono::year{1980} / 12 / 8,
                         std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::nanoseconds{-1}},
                         std::chrono::milliseconds{-2500}};
constexpr std::array<double, 4> four_numbers{1.5, -0.0, 3.14, 1e300};

// A member of a constant is a constant of its own.
static_assert(std::ranges::equal(cbor::structs::encode<all>(), ways::encoded(all)));
static_assert(std::ranges::equal(cbor::structs::encode<all.nested>(), ways::encoded(all.nested)));

} // namespace

TEST_CASE("encode leaves a std::vector as it was when its allocator throws at any growth")
{
    const report value{7, std::vector<std::string>(40, std::string(300, 'x'))};
    CHECK(allocations_of([&](auto &destination) { cbor::structs::encode(destination, value); }) >= 2);
    CHECK(allocations_of([&](auto &destination) { cbor::schema::encode(destination, value); }) >= 1);
}

// The compiler writes through other branches than a program does.
TEST_CASE("the item that the compiler made has the bytes that encode writes at run time")
{
    CHECK(std::ranges::equal(cbor::structs::encode<all>(), ways::encoded(all)));
    CHECK(std::ranges::equal(cbor::structs::encode<four_numbers>(), ways::encoded(four_numbers)));
    inner read{};
    CHECK(cbor::structs::decode(cbor::structs::encode<all.nested>(), read));
    CHECK(read == all.nested);
}
