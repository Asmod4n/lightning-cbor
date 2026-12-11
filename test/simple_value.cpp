#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

// Table 4 of RFC 8949, section 3.3, written from the RFC and not from the library: the numbers that no meaning is
// assigned to. 20 to 23 are false, true, null and undefined; 24 to 31 are reserved.
constexpr bool is_unassigned_by_table_4(unsigned number)
{
    return number <= 19 || (number >= 32 && number <= 255);
}

// Section 3.3: major type 7. A number below 24 stands in the initial byte; a number from 32 stands in one byte
// after the initial byte with the additional information 24.
constexpr unsigned major_type_7 = 7;
constexpr unsigned one_byte_follows = 24;

std::byte initial_byte(unsigned information)
{
    return static_cast<std::byte>((major_type_7 << 5) | information);
}

std::vector<std::byte> encoding_by_section_3_3(unsigned number)
{
    if (number < one_byte_follows)
        return {initial_byte(number)};
    return {initial_byte(one_byte_follows), static_cast<std::byte>(number)};
}

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

template <class T> cbor::decode_result the_read_of(const std::vector<std::byte> &bytes)
{
    T value{};
    return cbor::structs::decode(bytes, value);
}

struct note {
    std::uint8_t id;
    cbor::simple_value flag;
    bool operator==(const note &) const = default;
};

template <std::uint8_t N>
concept a_constant_simple_value_compiles = requires { typename std::integral_constant<std::uint8_t, cbor::simple_value{N}.number()>; };

template <class T>
concept cbor_schema_encodes = requires(std::vector<std::byte> &bytes, const T &value) { cbor::schema::encode(bytes, value); };

}
CBOR_DEFINE_TYPE(note, 2001);

// The constructor must take exactly the numbers that Table 4 leaves unassigned; any other number would let the
// type hold false, true, null, undefined or a reserved number under another name.
TEST_CASE("cbor::simple_value takes exactly the unassigned numbers of RFC 8949 Table 4")
{
    for (unsigned number = 0; number <= 255; ++number) {
        CAPTURE(number);
        const auto as_byte = static_cast<std::uint8_t>(number);
        if (is_unassigned_by_table_4(number))
            CHECK(cbor::simple_value{as_byte}.number() == number);
        else
            CHECK_THROWS_AS(cbor::simple_value{as_byte}, std::invalid_argument);
    }
    CHECK(cbor::simple_value{}.number() == 0);
}

// A constant of a reserved number must not compile, so that the wrong value is found before the program runs.
static_assert(a_constant_simple_value_compiles<0> && a_constant_simple_value_compiles<19>);
static_assert(!a_constant_simple_value_compiles<20> && !a_constant_simple_value_compiles<23>);
static_assert(!a_constant_simple_value_compiles<24> && !a_constant_simple_value_compiles<31>);
static_assert(a_constant_simple_value_compiles<32> && a_constant_simple_value_compiles<255>);

// The constructor takes a std::uint8_t only: an int of 300 would become 44 without a word.
static_assert(!std::is_constructible_v<cbor::simple_value, int>);
static_assert(!std::is_constructible_v<cbor::simple_value, unsigned>);

// Each simple value has a single encoding (section 3.3). The library must write that one, read it back and
// report a cut at its place.
TEST_CASE("every unassigned simple value is written as section 3.3 says, read back, and every cut fails")
{
    for (unsigned number = 0; number <= 255; ++number) {
        if (!is_unassigned_by_table_4(number))
            continue;
        CAPTURE(number);
        const cbor::simple_value value{static_cast<std::uint8_t>(number)};
        const std::vector<std::byte> bytes = encoded(value);
        CHECK(bytes == encoding_by_section_3_3(number));
        cbor::simple_value read{};
        auto r = cbor::structs::decode(bytes, read);
        CHECK(r);
        CHECK(r.offset == bytes.size());
        CHECK(read == value);
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            auto cut = cbor::structs::decode(std::span{bytes}.first(kept), read);
            CHECK(cut.ec == cbor::errc::unexpected_end);
            CHECK(cut.offset == kept);
        }
    }
}

// Appendix A gives simple(16) and simple(255); the library must read and write exactly those rows.
TEST_CASE("cbor::simple_value reads and writes the simple values of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        if (!row.diagnostic.starts_with("simple("))
            continue;
        ++rows;
        CAPTURE(row.diagnostic);
        const auto number = static_cast<std::uint8_t>(std::stoul(row.diagnostic.substr(7)));
        CHECK(encoded(cbor::simple_value{number}) == row.encoded);
        cbor::simple_value read{};
        auto r = cbor::structs::decode(row.encoded, read);
        CHECK(r);
        CHECK(read.number() == number);
    }
    CHECK(rows == 2);
}

// Every item of major type 7 in one or two bytes: the type takes the unassigned numbers, refuses the assigned ones
// and the floats as another type, and a two-byte form of a number below 32 is not well-formed (the MUST NOT of
// section 3.3).
TEST_CASE("cbor::simple_value reads each item of major type 7 as Table 4 and section 3.3 say")
{
    for (unsigned information = 0; information < one_byte_follows; ++information) {
        CAPTURE(information);
        const std::vector<std::byte> bytes{initial_byte(information)};
        auto r = the_read_of<cbor::simple_value>(bytes);
        if (is_unassigned_by_table_4(information))
            CHECK(r);
        else
            CHECK(r.ec == cbor::errc::incorrect_type);
    }
    for (unsigned number = 0; number <= 255; ++number) {
        CAPTURE(number);
        const std::vector<std::byte> bytes{initial_byte(one_byte_follows), static_cast<std::byte>(number)};
        auto r = the_read_of<cbor::simple_value>(bytes);
        if (number < 32)
            CHECK(r.ec == cbor::errc::not_well_formed);
        else
            CHECK(r);
    }
}

// A simple value is no false, true, null, undefined, number or float; one type takes one kind of item.
TEST_CASE("a simple value goes into no other type, and no other item goes into cbor::simple_value")
{
    const std::vector<std::byte> simple = encoded(cbor::simple_value{std::uint8_t{16}});
    CHECK(the_read_of<bool>(simple).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<std::nullptr_t>(simple).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::undefined_t>(simple).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<std::uint8_t>(simple).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<double>(simple).ec == cbor::errc::incorrect_type);

    CHECK(the_read_of<cbor::simple_value>(encoded(false)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::simple_value>(encoded(true)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::simple_value>(encoded(nullptr)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::simple_value>(encoded(cbor::undefined)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::simple_value>(encoded(1.5)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::simple_value>(encoded(std::uint8_t{16})).ec == cbor::errc::incorrect_type);
}

// The type stands where any data item stands, and a path reads it as a decode does.
TEST_CASE("cbor::simple_value in a struct, a vector, an optional, a map and a path")
{
    const note value{7, cbor::simple_value{std::uint8_t{200}}};
    const std::vector<std::byte> bytes = encoded(value);
    note read{};
    CHECK(cbor::structs::decode(bytes, read));
    CHECK(read == value);

    const std::vector<cbor::simple_value> many{cbor::simple_value{std::uint8_t{0}}, cbor::simple_value{std::uint8_t{255}}};
    std::vector<cbor::simple_value> many_read;
    CHECK(cbor::structs::decode(encoded(many), many_read));
    CHECK(many_read == many);

    const std::optional<cbor::simple_value> maybe{cbor::simple_value{std::uint8_t{19}}};
    std::optional<cbor::simple_value> maybe_read;
    CHECK(cbor::structs::decode(encoded(maybe), maybe_read));
    CHECK(maybe_read == maybe);

    const std::map<std::string, cbor::simple_value> named{{"a", cbor::simple_value{std::uint8_t{32}}}};
    std::map<std::string, cbor::simple_value> named_read;
    CHECK(cbor::structs::decode(encoded(named), named_read));
    CHECK(named_read == named);

    cbor::simple_value found{};
    CHECK(cbor::structs::at_path<"$.flag">(bytes, found));
    CHECK(found.number() == 200);
}

// Its size depends on its number, so cbor::schema, which gives each member a fixed size, must not take it.
static_assert(!cbor_schema_encodes<note>);
