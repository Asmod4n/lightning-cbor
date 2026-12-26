// cbor::schema writes and reads the structs of a sequence with one store for each member, or with one shuffle
// of the bytes of a struct in a vector register. A sequence of one struct has no room for a vector register,
// so it always goes member by member: a struct in a long sequence has the bytes, the value and the error that
// it has alone.
#include "ways.hpp"

#include <chrono>
#include <limits>
#include <variant>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif

namespace
{

enum class shade : std::int16_t { dark = -300, light = 300 };
enum class wide_flag : std::uint64_t { none = 0, all = 0xffffffffffffffffULL };
struct place {
    std::int8_t row;
    std::int32_t column;
    bool operator==(const place &) const = default;
};
// Every kind of member whose value is a run of its bytes in memory, with padding between the members.
struct of_every_kind {
    std::int8_t small;
    shade tone;
    place where;
    std::array<std::int16_t, 3> three;
    float ratio;
    std::chrono::sys_seconds at;
    bool on;
    std::nullptr_t nothing;
    std::uint64_t wide;
    double weight;
    bool operator==(const of_every_kind &) const = default;
};
struct wider_in_memory {
    std::uint8_t first;
    std::int64_t second;
    bool operator==(const wider_in_memory &) const = default;
};
struct wider_on_the_wire {
    std::int8_t a;
    std::uint8_t b;
    std::int8_t c;
    bool d;
    bool operator==(const wider_on_the_wire &) const = default;
};
// A date is computed and not copied, so no struct of this type goes through a vector register.
struct with_a_date {
    std::chrono::year_month_day day;
    std::int16_t number;
    bool operator==(const with_a_date &) const = default;
};
// No bit of a default value may stay in an element.
struct with_default_values {
    std::uint8_t count = 200;
    std::int8_t offset = -3;
    bool on = true;
    shade tone = shade::dark;
    std::array<std::int16_t, 2> pair{-1, 255};
    double weight = -1.5;
    std::chrono::sys_seconds at{std::chrono::seconds{-1}};
    bool operator==(const with_default_values &) const = default;
};
struct with_a_long_tag {
    std::int16_t depth;
    bool operator==(const with_a_long_tag &) const = default;
};
struct of_rare_kinds {
    std::array<with_a_long_tag, 2> nested;
    std::array<bool, 3> flags;
    std::monostate nothing;
    wide_flag flag;
#if defined(__STDCPP_FLOAT16_T__)
    std::float16_t half;
#endif
    std::int8_t last;
    bool operator==(const of_rare_kinds &) const = default;
};
// The greatest item that one vector register holds.
struct of_64_bytes_on_the_wire {
    std::array<std::uint64_t, 5> wide;
    std::int64_t stamp;
    std::uint32_t count;
    bool on;
    std::nullptr_t nothing;
    bool operator==(const of_64_bytes_on_the_wire &) const = default;
};
template <class E> struct in_a_vector {
    std::vector<E> elements;
    bool operator==(const in_a_vector &) const = default;
};
template <class E> struct in_a_span {
    std::span<const E> elements;
};

} // namespace
CBOR_DEFINE_TYPE(place, 2101);
CBOR_DEFINE_TYPE(of_every_kind, 2102);
CBOR_DEFINE_TYPE(wider_in_memory, 2103);
CBOR_DEFINE_TYPE(wider_on_the_wire, 2104);
CBOR_DEFINE_TYPE(with_a_date, 2105);
CBOR_DEFINE_TYPE(with_default_values, 2106);
CBOR_DEFINE_TYPE(with_a_long_tag, 70000);
CBOR_DEFINE_TYPE(of_rare_kinds, 2107);
CBOR_DEFINE_TYPE(of_64_bytes_on_the_wire, 2108);
template <class E> struct cbor::describe_members<in_a_vector<E>> {
    static constexpr std::uint64_t tag{2110};
};
template <class E> struct cbor::describe_members<in_a_span<E>> {
    static constexpr std::uint64_t tag{2110};
};
namespace
{

using ways::bytes;
using ways::encoded_by_schema;

// The values change sign from one element to the next and reach the least and the greatest value of each
// type.
template <class E> E element(std::size_t i)
{
    const bool odd = i % 2 == 1;
    const auto step = static_cast<std::int32_t>(i);
    const auto small = static_cast<std::int8_t>(odd ? -128 + step % 100 : 127 - step % 100);
    const std::int64_t signed_64 = odd ? std::numeric_limits<std::int64_t>::min() + step : step;
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    const auto seconds =
        std::chrono::sys_seconds{std::chrono::seconds{odd ? -1 - std::int64_t{step} : std::int64_t{1} << 40}};
    const shade tone = odd ? shade::dark : shade::light;
    if constexpr (std::same_as<E, of_every_kind>)
        return {
            small,
            tone,
            {static_cast<std::int8_t>(-small), odd ? std::numeric_limits<std::int32_t>::min() + step : step},
            {static_cast<std::int16_t>(-step), std::int16_t{32767}, std::int16_t{-32768}},
            odd ? -0.5F : 1.5F * static_cast<float>(step),
            seconds,
            odd,
            nullptr,
            odd ? greatest - i : i,
            odd ? -1.0e300 : 0.25 * step};
    else if constexpr (std::same_as<E, wider_in_memory>)
        return {static_cast<std::uint8_t>(i), signed_64};
    else if constexpr (std::same_as<E, wider_on_the_wire>)
        return {small, static_cast<std::uint8_t>(255 - i % 200),
                static_cast<std::int8_t>(i % 3 == 0 ? -128 : 127), !odd};
    else if constexpr (std::same_as<E, with_a_date>)
        return {std::chrono::year{2026} / 12 / std::chrono::day{static_cast<unsigned>(1 + i % 28)},
                static_cast<std::int16_t>(odd ? -step : step)};
    else if constexpr (std::same_as<E, with_default_values>)
        return {static_cast<std::uint8_t>(17 + i % 7), small,           odd,    tone,
                {small, static_cast<std::int16_t>(i)}, odd ? 0.0 : 2.0, seconds};
    else if constexpr (std::same_as<E, of_rare_kinds>)
        return {{{{static_cast<std::int16_t>(odd ? -32768 : 32767)}, {static_cast<std::int16_t>(i)}}},
                {odd, !odd, i % 3 == 0},
                std::monostate{},
                odd ? wide_flag::all : wide_flag::none,
#if defined(__STDCPP_FLOAT16_T__)
                static_cast<std::float16_t>(odd ? -1.5F : 0.25F),
#endif
                small};
    else
        return {{greatest - i, i, greatest / 3, i * 0x0101010101010101ULL, 1},
                signed_64,
                static_cast<std::uint32_t>(0xfffffff0U + i % 16),
                odd,
                nullptr};
}
template <class E> in_a_vector<E> the_first_elements(std::size_t count)
{
    in_a_vector<E> made;
    for (std::size_t i = 0; i < count; ++i)
        made.elements.push_back(element<E>(i));
    return made;
}
template <class E> std::size_t size_of_one()
{
    return encoded_by_schema(the_first_elements<E>(2)).size() -
           encoded_by_schema(the_first_elements<E>(1)).size();
}

template <class T> cbor::decode_result read_with(bool is_checked, const bytes &message, T &value)
{
    return is_checked ? cbor::schema::decode(message, value)
                      : cbor::schema::unverified_decode(message, value);
}

} // namespace

// The counts lie around the places where a load or a store of a register would leave the sequence.
TEST_CASE_TEMPLATE("a struct in a sequence has the bytes that it has alone, and comes back", E, of_every_kind,
                   wider_in_memory, wider_on_the_wire, with_a_date, with_default_values, of_rare_kinds,
                   of_64_bytes_on_the_wire)
{
    for (const std::size_t count : {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 17U, 64U, 1000U}) {
        CAPTURE(count);
        const in_a_vector<E> value = the_first_elements<E>(count);
        const bytes together = encoded_by_schema(value);
        bytes one_by_one(together.begin(),
                         together.end() - static_cast<std::ptrdiff_t>(count * size_of_one<E>()));
        for (const E &one : value.elements) {
            const bytes alone = encoded_by_schema(in_a_vector<E>{{one}});
            one_by_one.append_range(std::span{alone}.last(size_of_one<E>()));
        }
        CHECK(together == one_by_one);
        CHECK(together == encoded_by_schema(in_a_span<E>{value.elements}));
        // The room is exact, so no byte is written behind it.
        bytes exact(together.size());
        CHECK(cbor::schema::encode(std::span{exact}, value));
        CHECK(exact == together);
        for (const bool is_checked : {true, false}) {
            in_a_vector<E> read;
            CHECK(read_with(is_checked, together, read));
            CHECK(read == value);
        }
    }
}

// The first struct, one in the middle, and the last two, which lie too near the end for a vector register.
TEST_CASE_TEMPLATE(
    "a struct with a changed bit is read in a sequence as it is read alone, and each cut fails", E,
    of_every_kind, wider_in_memory, wider_on_the_wire, with_default_values, of_rare_kinds,
    of_64_bytes_on_the_wire)
{
    const in_a_vector<E> value = the_first_elements<E>(9);
    const bytes together = encoded_by_schema(value);
    const std::size_t size_of_the_heads = together.size() - value.elements.size() * size_of_one<E>();
    for (const bool is_checked : {true, false}) {
        CAPTURE(is_checked);
        for (const std::size_t at : {0U, 4U, 7U, 8U}) {
            const bytes alone = encoded_by_schema(in_a_vector<E>{{value.elements[at]}});
            const std::size_t place_of_the_struct = at * size_of_one<E>();
            for (std::size_t bit = 0; bit < 8 * size_of_one<E>(); ++bit) {
                CAPTURE(at);
                CAPTURE(bit);
                const std::size_t byte = size_of_the_heads + bit / 8;
                const auto turned = static_cast<std::byte>(1U << bit % 8);
                in_a_vector<E> read_alone, read_together;
                const auto of_one =
                    read_with(is_checked, ways::changed(alone, byte, {alone[byte] ^ turned}), read_alone);
                const auto of_all = read_with(
                    is_checked, ways::changed(together, place_of_the_struct + byte, {alone[byte] ^ turned}),
                    read_together);
                REQUIRE(of_all.ec == of_one.ec);
                if (!of_one) {
                    CHECK(of_all.offset == of_one.offset + place_of_the_struct);
                    continue;
                }
                // The changed struct is compared by its bytes, because a changed float can be a NaN.
                REQUIRE(read_together.elements.size() == value.elements.size());
                CHECK(encoded_by_schema(in_a_vector<E>{{read_together.elements[at]}}) ==
                      encoded_by_schema(read_alone));
                read_together.elements[at] = value.elements[at];
                CHECK(read_together == value);
            }
        }
        for (std::size_t count = 0; count < together.size(); ++count) {
            in_a_vector<E> read;
            CHECK(read_with(is_checked, ways::the_first(count, together), read).ec ==
                  cbor::errc::unexpected_end);
        }
    }
    if constexpr (std::same_as<E, of_64_bytes_on_the_wire>)
        CHECK(size_of_one<E>() == 64);
}
