#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace
{

// The compiler runs these reads, so each static_assert is a proof for its input: no read outside the bytes
// and no overflow. The values stand on the two sides of each bound of a type.
template <class T> constexpr bool the_value_comes_back(T value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T decoded{};
    auto read = cbor::structs::decode(encoded, decoded);
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        T cut = value;
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end || cut != T{})
            return false;
    }
    return read && std::bit_cast<std::array<std::byte, sizeof(T)>>(decoded) ==
                       std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
}

template <class T> constexpr bool it_holds_for_the_bounds_of()
{
    return the_value_comes_back(std::numeric_limits<T>::min()) && the_value_comes_back(T{-1}) &&
           the_value_comes_back(T{0}) && the_value_comes_back(std::numeric_limits<T>::max());
}

static_assert(it_holds_for_the_bounds_of<std::int8_t>());
static_assert(it_holds_for_the_bounds_of<std::int16_t>());
static_assert(it_holds_for_the_bounds_of<std::int32_t>());
static_assert(it_holds_for_the_bounds_of<std::int64_t>());
static_assert(the_value_comes_back(true) && the_value_comes_back(false));
static_assert(the_value_comes_back(1.5F) && the_value_comes_back(-0.0F));
static_assert(the_value_comes_back(1.1) && the_value_comes_back(std::numeric_limits<double>::denorm_min()));

template <class T> bool the_whole_text_is(const std::string &text, T &value)
{
    const auto [end, ec] = std::from_chars(std::to_address(text.begin()), std::to_address(text.end()), value);
    return ec == std::errc{} && end == std::to_address(text.end());
}

// The diagnostic notation of a floating-point number holds a point, or it is Infinity, -Infinity or NaN.
bool is_a_floating_point_number(const example &row, double &value)
{
    const std::string &d = row.diagnostic;
    const bool has_the_form = d.find('.') != std::string::npos || d == "Infinity" || d == "-Infinity" || d == "NaN";
    return has_the_form && the_whole_text_is(d, value);
}

std::uint64_t bits_of(double value)
{
    return std::bit_cast<std::uint64_t>(value);
}

}

// RFC 8949 Appendix A is the official list of examples. An int64 holds each integer of it but the two of
// 64 bits that only a uint64 or a bignum holds.
TEST_CASE("decode reads each integer of RFC 8949 Appendix A that an int64 holds")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        std::int64_t expected = 0;
        if (!the_whole_text_is(row.diagnostic, expected))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        std::int64_t value = 0;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(value == expected);
        CHECK(r.offset == row.encoded.size());
    }
    // 10 integers from 0 to 1000000000000 and 4 from -1 to -1000.
    CHECK(rows == 14);
}

// The two examples of 64 bits are well-formed integers that an int64 cannot hold. The declaration says that
// such a value is out of range, not a wrong value.
TEST_CASE("decode refuses an integer that the type cannot hold")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        if (row.diagnostic != "18446744073709551615" && row.diagnostic != "-18446744073709551616")
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        std::int64_t value = 7;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::result_out_of_range);
        CHECK(value == 0);
    }
    CHECK(rows == 2);

    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::int16_t{-129});
    std::int8_t small = 7;
    auto r = cbor::structs::decode(encoded, small);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::result_out_of_range);
}

// A test compares the bits of a float, never the float, so that -0.0 and a NaN are told apart.
TEST_CASE("decode reads each floating-point number of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    const std::vector<example> examples = examples_of_appendix_a();
    for (const example &row : examples) {
        double expected = 0;
        if (!is_a_floating_point_number(row, expected))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        double value = 0;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(r.offset == row.encoded.size());
        if (row.diagnostic == "NaN")
            CHECK(value != value);
        else
            CHECK(bits_of(value) == bits_of(expected));

        // The library writes the shortest floating-point encoding that preserves the value (RFC 8949,
        // section 4.1). The appendix gives Infinity, NaN and -Infinity in three widths; the shortest example
        // of a value is its preferred form, and every example of the value is written as that one.
        const std::vector<std::byte> *shortest = &row.encoded;
        for (const example &other : examples)
            if (other.diagnostic == row.diagnostic && other.encoded.size() < shortest->size())
                shortest = &other.encoded;
        std::vector<std::byte> written;
        cbor::structs::encode(written, value);
        CHECK(written == *shortest);
        const auto narrow = static_cast<float>(value);
        if (bits_of(static_cast<double>(narrow)) == bits_of(value)) {
            std::vector<std::byte> of_a_float;
            cbor::structs::encode(of_a_float, narrow);
            CHECK(of_a_float == *shortest);
        }
    }
    // 13 numbers with a point, and Infinity, NaN and -Infinity in each of the three widths.
    CHECK(rows == 22);
}

// A float takes a number of double width only when it holds the same value. The other case is a loss that
// the caller did not ask for.
TEST_CASE("a float takes a double only with no loss")
{
    std::vector<std::byte> exact;
    cbor::structs::encode(exact, 1.5);
    float value = 0;
    auto good = cbor::structs::decode(exact, value);
    CHECK(good);
    CHECK(std::bit_cast<std::uint32_t>(value) == std::bit_cast<std::uint32_t>(1.5F));

    // An infinity and the greatest float have a float of the same value, with either sign.
    const double greatest = std::numeric_limits<float>::max();
    for (const double kept : {std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
                              greatest, -greatest}) {
        CAPTURE(kept);
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, kept);
        float narrow = 7;
        auto r = cbor::structs::decode(encoded, narrow);
        CHECK(r);
        CHECK(static_cast<double>(narrow) == kept);
    }

    // The next double above the greatest float has no float.
    const double above = std::nextafter(greatest, std::numeric_limits<double>::infinity());
    for (const double lossy : {1.1, 1.0e300, -1.0e300, above, -above}) {
        CAPTURE(lossy);
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, lossy);
        float narrow = 7;
        auto r = cbor::structs::decode(encoded, narrow);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::result_out_of_range);
        CHECK(std::bit_cast<std::uint32_t>(narrow) == 0);
    }
}

// A NaN stays true to its bits: the sign and the payload come back, also through a wider type.
TEST_CASE("a NaN keeps its sign and its payload")
{
    const std::uint32_t quiet_nan_with_a_payload_and_a_sign = std::bit_cast<std::uint32_t>(
        -std::numeric_limits<float>::quiet_NaN()) | std::uint32_t{1};
    const float nan = std::bit_cast<float>(quiet_nan_with_a_payload_and_a_sign);
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, nan);

    float same_width = 0;
    auto first = cbor::structs::decode(encoded, same_width);
    CHECK(first);
    CHECK(std::bit_cast<std::uint32_t>(same_width) == quiet_nan_with_a_payload_and_a_sign);

    double wider = 0;
    auto second = cbor::structs::decode(encoded, wider);
    CHECK(second);
    std::vector<std::byte> as_double;
    cbor::structs::encode(as_double, wider);
    float back = 0;
    auto third = cbor::structs::decode(as_double, back);
    CHECK(third);
    CHECK(std::bit_cast<std::uint32_t>(back) == quiet_nan_with_a_payload_and_a_sign);
}

// A float takes a double only with no loss, and a NaN is no exception. The lowest bit of the payload of this
// NaN has no place in binary32, so the write keeps eight bytes and the read into a float refuses it.
TEST_CASE("a float refuses a NaN whose payload loses bits")
{
    const double nan_with_the_lowest_payload_bit =
        std::bit_cast<double>(std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN()) | std::uint64_t{1});
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, nan_with_the_lowest_payload_bit);
    const std::size_t size_of_a_double_with_its_head = 1 + sizeof(double);
    CHECK(encoded.size() == size_of_a_double_with_its_head);
    float narrow = 7;
    auto r = cbor::structs::decode(encoded, narrow);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::result_out_of_range);
    CHECK(r.offset == 0);
    CHECK(std::bit_cast<std::uint32_t>(narrow) == 0);
}

TEST_CASE("decode reads false, true and null of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        CAPTURE(row.diagnostic);
        std::vector<std::byte> written;
        if (row.diagnostic == "false" || row.diagnostic == "true") {
            ++rows;
            bool value = row.diagnostic == "false";
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK(r);
            CHECK(value == (row.diagnostic == "true"));
            cbor::structs::encode(written, value);
            CHECK(written == row.encoded);
        } else if (row.diagnostic == "null") {
            ++rows;
            std::nullptr_t value = nullptr;
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK(r);
            cbor::structs::encode(written, nullptr);
            CHECK(written == row.encoded);
        } else {
            // Every other example is not a bool. This holds the simple values 16 and 255 and undefined, which
            // share the major type of a bool.
            bool value = true;
            auto r = cbor::structs::decode(row.encoded, value);
            CHECK_FALSE(r);
            CHECK_FALSE(value);
        }
    }
    CHECK(rows == 3);
}
