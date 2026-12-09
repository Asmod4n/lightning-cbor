#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <variant>
#include <vector>

// encode writes the structs of a sequence in more than one way: one store for each member, or one shuffle of
// the bytes of a struct, with vectors of the width that the processor has. The build of the tests compiles this
// file once for each width that the library can be told to prefer. Each case holds for every width, because
// the width is no part of the declaration of encode.
namespace
{

enum class shade : std::int16_t { dark = -300, light = 300 };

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

// More bytes in memory than on the wire: the last elements are held back by the end of the room on the wire.
struct wider_in_memory {
    std::uint8_t first;
    std::int64_t second;
    bool operator==(const wider_in_memory &) const = default;
};

// More bytes on the wire than in memory: the last elements are held back by the end of the elements in memory.
struct wider_on_the_wire {
    std::int8_t a;
    std::uint8_t b;
    std::int8_t c;
    bool d;
    bool operator==(const wider_on_the_wire &) const = default;
};

// A member that is computed and not copied, so the struct is written with one store for each member.
struct with_a_date {
    std::chrono::year_month_day day;
    std::int16_t number;
    bool operator==(const with_a_date &) const = default;
};

// Every member has a default value that is not zero. An element is written with its own values and with no bit
// of a default value.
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

enum class wide_flag : std::uint64_t { none = 0, all = 0xffffffffffffffffULL };

// A nested struct whose tag head has five bytes.
struct with_a_long_tag {
    std::int16_t depth;
    bool operator==(const with_a_long_tag &) const = default;
};

// The kinds of members that the other types do not hold: a std::array of structs, a std::array of bool, a
// std::monostate, an enumeration over 64 bits, and a float of 16 bits where the compiler has one.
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

// An item of 64 bytes: the greatest that one wide vector holds.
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

template <class E> E element_number(std::size_t i);

// The values change sign from one element to the next and reach the least and the greatest value of each type.
template <> of_every_kind element_number<of_every_kind>(std::size_t i)
{
    const bool odd = i % 2 == 1;
    const auto step = static_cast<std::int32_t>(i);
    return {static_cast<std::int8_t>(odd ? -128 + step % 100 : 127 - step % 100),
            odd ? shade::dark : shade::light,
            {static_cast<std::int8_t>(odd ? -1 : 1), odd ? std::numeric_limits<std::int32_t>::min() + step : step},
            {static_cast<std::int16_t>(-step), std::int16_t{32767}, std::int16_t{-32768}},
            odd ? -0.5F : 1.5F * static_cast<float>(step),
            std::chrono::sys_seconds{std::chrono::seconds{odd ? -1 - std::int64_t{step} : std::int64_t{1} << 40}},
            odd,
            nullptr,
            odd ? std::numeric_limits<std::uint64_t>::max() - i : i,
            odd ? -1.0e300 : 0.25 * static_cast<double>(step)};
}
template <> wider_in_memory element_number<wider_in_memory>(std::size_t i)
{
    return {static_cast<std::uint8_t>(i), i % 2 == 1 ? std::numeric_limits<std::int64_t>::min() + static_cast<std::int64_t>(i)
                                                      : static_cast<std::int64_t>(i)};
}
template <> wider_on_the_wire element_number<wider_on_the_wire>(std::size_t i)
{
    return {static_cast<std::int8_t>(i % 2 == 1 ? -1 - static_cast<int>(i % 100) : static_cast<int>(i % 100)),
            static_cast<std::uint8_t>(255 - i % 200), static_cast<std::int8_t>(i % 3 == 0 ? -128 : 127), i % 2 == 0};
}
template <> with_default_values element_number<with_default_values>(std::size_t i)
{
    const bool odd = i % 2 == 1;
    return {static_cast<std::uint8_t>(17 + i % 7),
            static_cast<std::int8_t>(odd ? 4 : -4),
            odd,
            odd ? shade::light : shade::dark,
            {static_cast<std::int16_t>(odd ? 256 : -256), static_cast<std::int16_t>(i)},
            odd ? 0.0 : 2.0,
            std::chrono::sys_seconds{std::chrono::seconds{odd ? 86400 : -86400}}};
}
template <> of_rare_kinds element_number<of_rare_kinds>(std::size_t i)
{
    const bool odd = i % 2 == 1;
    return {{{{static_cast<std::int16_t>(odd ? -32768 : 32767)}, {static_cast<std::int16_t>(i)}}},
            {odd, !odd, i % 3 == 0},
            std::monostate{},
            odd ? wide_flag::all : wide_flag::none,
#if defined(__STDCPP_FLOAT16_T__)
            static_cast<std::float16_t>(odd ? -1.5F : 0.25F),
#endif
            static_cast<std::int8_t>(odd ? -128 : 127)};
}
template <> of_64_bytes_on_the_wire element_number<of_64_bytes_on_the_wire>(std::size_t i)
{
    const bool odd = i % 2 == 1;
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    return {{greatest - i, i, greatest / 3, i * 0x0101010101010101ULL, 1},
            odd ? std::numeric_limits<std::int64_t>::min() + static_cast<std::int64_t>(i) : static_cast<std::int64_t>(i),
            static_cast<std::uint32_t>(0xfffffff0U + i % 16),
            odd,
            nullptr};
}
template <> with_a_date element_number<with_a_date>(std::size_t i)
{
    return {std::chrono::year{2026} / std::chrono::December / std::chrono::day{static_cast<unsigned>(1 + i % 28)},
            static_cast<std::int16_t>(i % 2 == 1 ? -static_cast<int>(i) : static_cast<int>(i))};
}

template <class E> std::vector<E> elements_up_to(std::size_t count)
{
    std::vector<E> made;
    for (std::size_t i = 0; i < count; ++i)
        made.push_back(element_number<E>(i));
    return made;
}

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

// The counts lie around the places where a wide load or a wide store would leave the sequence: none, one, a
// few, and enough for many whole vectors.

}
CBOR_DEFINE_TYPE_MEMBERS(place, 2101);
CBOR_DEFINE_TYPE_MEMBERS(of_every_kind, 2102);
CBOR_DEFINE_TYPE_MEMBERS(wider_in_memory, 2103);
CBOR_DEFINE_TYPE_MEMBERS(wider_on_the_wire, 2104);
CBOR_DEFINE_TYPE_MEMBERS(with_a_date, 2105);
CBOR_DEFINE_TYPE_MEMBERS(with_default_values, 2106);
CBOR_DEFINE_TYPE_MEMBERS(with_a_long_tag, 70000);
CBOR_DEFINE_TYPE_MEMBERS(of_rare_kinds, 2107);
CBOR_DEFINE_TYPE_MEMBERS(of_64_bytes_on_the_wire, 2108);
template <class E> struct cbor::describe_members<in_a_vector<E>> {
    static constexpr std::uint64_t tag_number{2110};
};
template <class E> struct cbor::describe_members<in_a_span<E>> {
    static constexpr std::uint64_t tag_number{2110};
};
namespace
{

constexpr std::array<std::size_t, 13> counts{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 17, 64, 1000};

} // namespace

TEST_CASE_TEMPLATE("a vector of structs is decoded to the values that were encoded", E, of_every_kind, wider_in_memory,
                   wider_on_the_wire, with_a_date, with_default_values, of_rare_kinds,
                   of_64_bytes_on_the_wire)
{
    for (const std::size_t count : counts) {
        const in_a_vector<E> written{elements_up_to<E>(count)};
        in_a_vector<E> read;
        const std::vector<std::byte> bytes = encoded(written);
        const auto result = cbor::schema::decode(bytes, read);
        CAPTURE(count);
        CHECK(result);
        CHECK(read == written);
    }
}

// A sequence of one element has no room for a wide load or a wide store, so its element is written member by
// member. The bytes of each element of a longer sequence are the bytes of that element when it stands alone.
TEST_CASE_TEMPLATE("each element of a vector has the bytes it has alone", E, of_every_kind, wider_in_memory,
                   wider_on_the_wire, with_a_date, with_default_values, of_rare_kinds,
                   of_64_bytes_on_the_wire)
{
    const std::size_t size_of_one =
        encoded(in_a_vector<E>{elements_up_to<E>(2)}).size() - encoded(in_a_vector<E>{elements_up_to<E>(1)}).size();
    for (const std::size_t count : counts) {
        const std::vector<E> elements = elements_up_to<E>(count);
        const std::vector<std::byte> together = encoded(in_a_vector<E>{elements});
        const std::size_t size_of_the_heads = together.size() - count * size_of_one;
        CAPTURE(count);
        for (const auto [i, of_the_element] :
             std::views::enumerate(std::span{together}.subspan(size_of_the_heads) | std::views::chunk(size_of_one))) {
            const std::vector<std::byte> alone = encoded(in_a_vector<E>{{elements[static_cast<std::size_t>(i)]}});
            CAPTURE(i);
            CHECK(std::ranges::equal(of_the_element, std::span{alone}.last(size_of_one)));
        }
    }
}

TEST_CASE_TEMPLATE("a span of structs has the bytes of the vector", E, of_every_kind, wider_in_memory, wider_on_the_wire,
                   of_rare_kinds, of_64_bytes_on_the_wire)
{
    for (const std::size_t count : counts) {
        const std::vector<E> elements = elements_up_to<E>(count);
        CAPTURE(count);
        CHECK(encoded(in_a_span<E>{elements}) == encoded(in_a_vector<E>{elements}));
    }
}

// The room of a span is exact: encode writes the item and no byte behind it.
TEST_CASE_TEMPLATE("encode into a span writes no byte behind the item", E, of_every_kind, wider_in_memory, wider_on_the_wire,
                   of_rare_kinds, of_64_bytes_on_the_wire)
{
    constexpr std::byte untouched{0xa5};
    constexpr std::size_t bytes_behind = 80;
    for (const std::size_t count : counts) {
        const in_a_vector<E> written{elements_up_to<E>(count)};
        const std::vector<std::byte> expected = encoded(written);
        std::vector<std::byte> room(expected.size() + bytes_behind, untouched);
        const auto result = cbor::schema::encode(std::span{room}.first(expected.size()), written);
        CAPTURE(count);
        CHECK(result);
        CHECK(result.size == expected.size());
        CHECK(std::ranges::equal(std::span{room}.first(expected.size()), expected));
        CHECK(std::ranges::all_of(std::span{room}.last(bytes_behind), [&](std::byte b) { return b == untouched; }));
    }
}

namespace
{

// The places in a vector of nine structs whose elements are read in different ways by a wide read: the first,
// one in the middle, and the last two, which lie too near the end for a wide read.
constexpr std::size_t count_of_the_changed_vector = 9;
constexpr std::array<std::size_t, 4> changed_elements{0, 4, 7, 8};
constexpr unsigned bits_of_a_byte = 8;

enum class reader { decode, unverified_decode };

template <class T> auto read_with(reader which, const std::vector<std::byte> &bytes, T &value)
{
    return which == reader::decode ? cbor::schema::decode(bytes, value) : cbor::schema::unverified_decode(bytes, value);
}

} // namespace

// A vector of one struct is read member by member. A change of one bit of a struct in a longer vector must give
// what the same change gives there: the same refusal with the same error at the same place of the struct, or the
// same value. So a wide read accepts nothing that the read of one struct refuses, and gives no other value.
TEST_CASE_TEMPLATE("a changed bit of a struct in a vector is read as in a vector of that struct alone", E, of_every_kind,
                   wider_in_memory, wider_on_the_wire, with_default_values, of_rare_kinds, of_64_bytes_on_the_wire)
{
    const std::vector<E> elements = elements_up_to<E>(count_of_the_changed_vector);
    const std::vector<std::byte> together = encoded(in_a_vector<E>{elements});
    const std::size_t size_of_one =
        encoded(in_a_vector<E>{elements_up_to<E>(2)}).size() - encoded(in_a_vector<E>{elements_up_to<E>(1)}).size();
    const std::size_t size_of_the_heads = together.size() - elements.size() * size_of_one;
    for (const reader which : {reader::decode, reader::unverified_decode}) {
        for (const std::size_t changed : changed_elements) {
            const std::vector<std::byte> alone = encoded(in_a_vector<E>{{elements[changed]}});
            for (std::size_t byte = 0; byte < size_of_one; ++byte) {
                for (unsigned bit = 0; bit < bits_of_a_byte; ++bit) {
                    const std::byte turned{static_cast<unsigned char>(1U << bit)};
                    std::vector<std::byte> changed_alone = alone;
                    changed_alone[size_of_the_heads + byte] ^= turned;
                    std::vector<std::byte> changed_together = together;
                    changed_together[size_of_the_heads + changed * size_of_one + byte] ^= turned;
                    in_a_vector<E> read_alone;
                    in_a_vector<E> read_together;
                    const auto result_alone = read_with(which, changed_alone, read_alone);
                    const auto result_together = read_with(which, changed_together, read_together);
                    CAPTURE(changed);
                    CAPTURE(byte);
                    CAPTURE(bit);
                    REQUIRE(static_cast<bool>(result_together) == static_cast<bool>(result_alone));
                    if (!result_alone) {
                        CHECK(result_together.ec == result_alone.ec);
                        CHECK(result_together.offset == result_alone.offset + changed * size_of_one);
                    } else {
                        // The values are compared as bytes, because a changed float can be a NaN.
                        REQUIRE(read_together.elements.size() == elements.size());
                        CHECK(encoded(in_a_vector<E>{{read_together.elements[changed]}}) == encoded(read_alone));
                        read_together.elements[changed] = elements[changed];
                        CHECK(read_together.elements == elements);
                    }
                }
            }
        }
    }
}

// unverified_decode checks no type, so a bool takes whatever byte stands at its place. RFC 8949 section 3.3 gives
// true one byte only, so only that byte may become true; every other byte, undefined and null among them, must
// become false, and the wide read must give what the read of one struct gives. Every value of the byte is tried.
TEST_CASE("unverified_decode reads a bool as true only from the byte of true, alone and in a wide read")
{
    std::vector<std::byte> byte_of_true;
    cbor::structs::encode(byte_of_true, true);
    REQUIRE(byte_of_true.size() == 1);
    const std::vector<of_every_kind> elements = elements_up_to<of_every_kind>(count_of_the_changed_vector);
    of_every_kind with_true = elements.front();
    with_true.on = true;
    of_every_kind with_false = elements.front();
    with_false.on = false;
    const std::vector<std::byte> one_true = encoded(in_a_vector<of_every_kind>{{with_true}});
    const std::vector<std::byte> one_false = encoded(in_a_vector<of_every_kind>{{with_false}});
    REQUIRE(one_true.size() == one_false.size());
    const auto differ = std::ranges::mismatch(one_true, one_false);
    REQUIRE(differ.in1 != one_true.end());
    const auto place_alone = static_cast<std::size_t>(differ.in1 - one_true.begin());
    const std::vector<std::byte> together = encoded(in_a_vector<of_every_kind>{elements});
    const std::size_t size_of_one = encoded(in_a_vector<of_every_kind>{elements_up_to<of_every_kind>(2)}).size() -
                                    encoded(in_a_vector<of_every_kind>{elements_up_to<of_every_kind>(1)}).size();
    const std::size_t size_of_the_heads = together.size() - elements.size() * size_of_one;
    const std::size_t place_in_one = place_alone - size_of_the_heads;
    const unsigned values_of_a_byte = 256;
    for (unsigned value = 0; value < values_of_a_byte; ++value) {
        const std::byte b{static_cast<unsigned char>(value)};
        CAPTURE(value);
        const bool expected = b == byte_of_true.front();
        std::vector<std::byte> alone = one_true;
        alone[place_alone] = b;
        in_a_vector<of_every_kind> read_alone;
        REQUIRE(cbor::schema::unverified_decode(alone, read_alone));
        REQUIRE(read_alone.elements.size() == 1);
        CHECK(read_alone.elements.front().on == expected);
        std::vector<std::byte> all = together;
        for (const std::size_t changed : changed_elements)
            all[size_of_the_heads + changed * size_of_one + place_in_one] = b;
        in_a_vector<of_every_kind> read_together;
        REQUIRE(cbor::schema::unverified_decode(all, read_together));
        REQUIRE(read_together.elements.size() == elements.size());
        for (const std::size_t changed : changed_elements) {
            CAPTURE(changed);
            CHECK(read_together.elements[changed].on == expected);
        }
    }
}

// A message that ends inside its structs is refused by every reader, and no reader reads behind its end.
TEST_CASE_TEMPLATE("a vector of structs that is cut short is refused", E, of_every_kind, wider_in_memory, wider_on_the_wire,
                   of_rare_kinds, of_64_bytes_on_the_wire)
{
    const std::vector<std::byte> whole = encoded(in_a_vector<E>{elements_up_to<E>(count_of_the_changed_vector)});
    for (const reader which : {reader::decode, reader::unverified_decode}) {
        for (std::size_t size = 0; size < whole.size(); ++size) {
            // The copy has exactly `size` bytes, so a read behind them is a read behind the allocation.
            const std::vector<std::byte> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
            in_a_vector<E> read;
            CAPTURE(size);
            CHECK_FALSE(read_with(which, cut, read));
        }
    }
}

// The item of this type has the size of the widest vector, so a wide read and a wide store take it whole.
TEST_CASE("the item of the widest struct has 64 bytes")
{
    constexpr std::size_t bytes_of_the_widest_vector = 64;
    CHECK(encoded(in_a_vector<of_64_bytes_on_the_wire>{elements_up_to<of_64_bytes_on_the_wire>(2)}).size() -
              encoded(in_a_vector<of_64_bytes_on_the_wire>{elements_up_to<of_64_bytes_on_the_wire>(1)}).size() ==
          bytes_of_the_widest_vector);
}
