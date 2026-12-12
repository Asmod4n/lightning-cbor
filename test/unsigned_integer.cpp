#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

// The compiler runs these reads. A read outside the bytes, of memory that is not alive, or with an overflow
// is not a constant expression, so each static_assert below is a proof for its input.
template <class T> constexpr bool the_value_comes_back(T value)
{
    std::array<std::byte, 1 + sizeof(T)> encoded{};
    auto written = cbor::structs::encode(std::span{encoded}, value);
    T decoded{};
    auto read = cbor::structs::decode(encoded, decoded);
    return written && read && decoded == value && read.offset == written.offset;
}

// Every cut of an encoded integer is read at compile time: each one must give unexpected_end and read no
// byte past the cut.
template <class T> constexpr bool every_cut_is_an_unexpected_end(T value)
{
    std::array<std::byte, 1 + sizeof(T)> encoded{};
    auto written = cbor::structs::encode(std::span{encoded}, value);
    if (!written)
        return false;
    for (std::size_t kept = 0; kept < written.offset; ++kept) {
        T decoded = value;
        auto read = cbor::structs::decode(std::span{encoded}.first(kept), decoded);
        if (read || read.ec != cbor::errc::unexpected_end || read.offset != kept || decoded != T{})
            return false;
    }
    return true;
}

template <class T> constexpr bool it_holds_for_the_bounds_of()
{
    return the_value_comes_back(T{0}) && the_value_comes_back(std::numeric_limits<T>::max()) &&
           every_cut_is_an_unexpected_end(std::numeric_limits<T>::max());
}

static_assert(it_holds_for_the_bounds_of<std::uint8_t>());
static_assert(it_holds_for_the_bounds_of<std::uint16_t>());
static_assert(it_holds_for_the_bounds_of<std::uint32_t>());
static_assert(it_holds_for_the_bounds_of<std::uint64_t>());

bool is_an_unsigned_integer_of_64_bits(const example &row, std::uint64_t &value)
{
    const auto &text = row.diagnostic;
    const auto [end, ec] = std::from_chars(std::to_address(text.begin()), std::to_address(text.end()), value);
    return ec == std::errc{} && end == std::to_address(text.end());
}

}

// RFC 8949 Appendix A is the official list of examples. Each unsigned integer of it must decode to its value.
TEST_CASE("decode reads each unsigned integer of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        std::uint64_t expected = 0;
        if (!is_an_unsigned_integer_of_64_bits(row, expected))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        std::uint64_t value = 0;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(value == expected);
        CHECK(r.offset == row.encoded.size());
    }
    // The appendix holds 11 unsigned integers that fit 64 bits. A parser of the table that finds fewer would
    // let this test pass with nothing checked.
    CHECK(rows == 11);
}

// The declaration says that an error leaves T{} in the value, and that the result names the kind and the place.
TEST_CASE("decode gives the kind and the place of an error and empties the value")
{
    const std::uint32_t set_before_the_call = 7;

    SUBCASE("an empty input ends before the item")
    {
        std::uint32_t value = set_before_the_call;
        auto r = cbor::structs::decode(std::vector<std::byte>{}, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::unexpected_end);
        CHECK(r.offset == 0);
        CHECK(value == 0);
    }
    SUBCASE("a value that the type cannot hold is out of range")
    {
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, std::numeric_limits<std::uint16_t>::max());
        std::uint8_t value = 1;
        auto r = cbor::structs::decode(encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::value_out_of_range);
        CHECK(value == 0);
    }
    SUBCASE("every other example of Appendix A is not an unsigned integer")
    {
        for (const example &row : examples_of_appendix_a()) {
            std::uint64_t unused = 0;
            if (is_an_unsigned_integer_of_64_bits(row, unused))
                continue;
            CAPTURE(row.diagnostic);
            std::uint64_t value = set_before_the_call;
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK_FALSE(r);
            // Only the outermost item is read. The examples write an indefinite length as "_" right
            // after the opening bracket.
            const bool has_indefinite_length = row.diagnostic.size() > 1 && row.diagnostic[1] == '_';
            CHECK(r.ec == (has_indefinite_length ? cbor::errc::indefinite_length : cbor::errc::incorrect_type));
            CHECK(r.offset == 0);
            CHECK(value == 0);
        }
    }
}

// The declaration of encode names two destinations. Both must give the same bytes, and a destination that
// is too small must stay an error and not a write past its end.
TEST_CASE("encode writes the same bytes into a span and into a vector")
{
    const std::uint32_t value = 1000000;
    std::vector<std::byte> grown;
    cbor::structs::encode(grown, value);
    std::array<std::byte, 1 + sizeof(value)> fixed{};
    auto written = cbor::structs::encode(std::span{fixed}, value);
    CHECK(written);
    CHECK(written.offset == fixed.size());
    CHECK(std::ranges::equal(grown, fixed));

    std::array<std::byte, sizeof(value)> too_small{};
    auto refused = cbor::structs::encode(std::span{too_small}, value);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::output_too_small);
    CHECK(refused.offset == 0);
}

// The declaration of encode takes any contiguous range of bytes of a fixed size as its destination. Each kind
// of such a range must give the bytes of the vector form, and a range that is too small must stay an error.
TEST_CASE("encode writes into a std::array, a C array and a std::span of each extent")
{
    const std::uint32_t value = 1000000;
    std::vector<std::byte> grown;
    cbor::structs::encode(grown, value);

    std::array<std::byte, 1 + sizeof(value)> into_an_array{};
    const cbor::encode_result by_array = cbor::structs::encode(into_an_array, value);
    CHECK(by_array);
    CHECK(by_array.offset == grown.size());
    CHECK(std::ranges::equal(into_an_array, grown));

    std::byte into_a_c_array[1 + sizeof(value)]{};
    const cbor::encode_result by_c_array = cbor::structs::encode(into_a_c_array, value);
    CHECK(by_c_array);
    CHECK(std::ranges::equal(into_a_c_array, grown));

    std::array<unsigned char, 1 + sizeof(value)> behind_a_span{};
    const cbor::encode_result by_dynamic_span =
        cbor::structs::encode(std::span<unsigned char>{behind_a_span}, value);
    CHECK(by_dynamic_span);
    CHECK(by_dynamic_span.offset == grown.size());

    std::array<std::byte, sizeof(value)> too_small{};
    const cbor::encode_result refused = cbor::structs::encode(too_small, value);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::output_too_small);
}

// The result of an encode into a std::vector says where the item ends, as std::to_chars and std::format_to do.
// The vector here holds an item before the call, so the end is not the count of the appended bytes.
TEST_CASE("encode into a vector gives the end of the item in the vector")
{
    const std::uint32_t first = 1000000;
    const std::uint8_t second = 7;
    std::vector<std::byte> only_first;
    cbor::structs::encode(only_first, first);
    std::vector<std::byte> only_second;
    cbor::structs::encode(only_second, second);

    std::vector<std::byte> grown;
    const cbor::encode_result after_first = cbor::structs::encode(grown, first);
    CHECK(after_first);
    CHECK(after_first.offset == only_first.size());
    const cbor::encode_result after_second = cbor::structs::encode(grown, second);
    CHECK(after_second);
    CHECK(after_second.offset == only_first.size() + only_second.size());
    CHECK(after_second.offset == grown.size());
}

// Bytes are accepted as char, unsigned char and std::byte.
TEST_CASE_TEMPLATE("encode and decode take each byte type", B, std::byte, unsigned char, char)
{
    std::vector<B> encoded;
    cbor::structs::encode(encoded, std::uint16_t{1000});
    std::uint16_t value = 0;
    auto r = cbor::structs::decode(encoded, value);
    CHECK(r);
    CHECK(value == 1000);
}
