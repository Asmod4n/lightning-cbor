#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

// A list of arguments by position: the second place is "not given" and the third is "given as nothing".
struct call {
    std::uint8_t first;
    cbor::undefined_t not_given;
    std::nullptr_t nothing;
    constexpr bool operator==(const call &) const = default;
};

// Each struct holds undefined at one more place where cbor::schema takes null.
struct in_a_tuple {
    std::tuple<std::uint8_t, cbor::undefined_t, std::nullptr_t> by_position;
};
struct in_a_vector {
    std::vector<cbor::undefined_t> many;
};
struct in_an_optional {
    std::optional<cbor::undefined_t> maybe;
};
struct in_a_variant {
    std::variant<cbor::undefined_t, std::uint8_t> either;
};

template <class T>
concept cbor_schema_encodes = requires(std::vector<std::byte> &bytes, const T &value) { cbor::schema::encode(bytes, value); };

template <class T>
concept cbor_schema_decodes = requires(const std::vector<std::byte> &bytes, T &value) {
    cbor::schema::decode(bytes, value);
    cbor::schema::unverified_decode(bytes, value);
};

// The compiler runs the round trip and every cut, so no read goes outside the bytes. The value that is read
// starts as another value where the type has one.
template <class T> constexpr bool it_comes_back_in_cbor_structs_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, value);
    T decoded{};
    auto read = cbor::structs::decode(encoded, decoded);
    if (!read || read.offset != encoded.size() || !(decoded == value))
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        T cut{};
        auto r = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

}
CBOR_DEFINE_TYPE_MEMBERS(call, 2001);
CBOR_DEFINE_TYPE_MEMBERS(in_a_tuple, 2001);
CBOR_DEFINE_TYPE_MEMBERS(in_a_vector, 2001);
CBOR_DEFINE_TYPE_MEMBERS(in_an_optional, 2001);
CBOR_DEFINE_TYPE_MEMBERS(in_a_variant, 2001);
namespace
{

static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(cbor::undefined));
static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(call{7, cbor::undefined, nullptr}));
static_assert([] {
    std::vector<cbor::undefined_t> many(3);
    return it_comes_back_in_cbor_structs_and_every_cut_fails(many);
}());

// unverified_decode reads a bool with one bit test. That test is exact only while cbor::schema writes nothing but
// false and true in the place of a bool, so cbor::schema takes undefined at no place. cbor::structs takes it.
static_assert(!cbor_schema_encodes<call> && !cbor_schema_decodes<call>);
static_assert(!cbor_schema_encodes<in_a_tuple> && !cbor_schema_decodes<in_a_tuple>);
static_assert(!cbor_schema_encodes<in_a_vector> && !cbor_schema_decodes<in_a_vector>);
static_assert(!cbor_schema_encodes<in_an_optional> && !cbor_schema_decodes<in_an_optional>);
static_assert(!cbor_schema_encodes<in_a_variant> && !cbor_schema_decodes<in_a_variant>);

// The type is no struct, though it is an aggregate class: a struct is a map, and undefined is one byte. So it
// names no tag and a cbor::tagged_item holds it.
static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(cbor::tagged_item<cbor::undefined_t, 1705>{}));

template <class T> cbor::decode_result the_read_of(const std::vector<std::byte> &encoded)
{
    T value{};
    return cbor::structs::decode(encoded, value);
}

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

}

// RFC 8949 Appendix A gives the encoding of undefined. The library must write exactly it, and read it.
TEST_CASE("cbor::undefined is written as the row undefined of RFC 8949 Appendix A, and read from it")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        if (row.diagnostic != "undefined")
            continue;
        ++rows;
        CHECK(encoded(cbor::undefined) == row.encoded);
        CHECK(the_read_of<cbor::undefined_t>(row.encoded));
        CHECK(the_read_of<cbor::undefined_t>(row.encoded).offset == row.encoded.size());
    }
    CHECK(rows == 1);
}

// The declaration says: the type takes undefined and no other item, and no other type takes undefined. A
// decoder that took null for undefined would lose the difference that the type exists for.
TEST_CASE("undefined goes into no other type, and no other item goes into cbor::undefined_t")
{
    const std::vector<std::byte> undefined = encoded(cbor::undefined);
    CHECK(the_read_of<std::nullptr_t>(undefined).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<bool>(undefined).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<std::uint8_t>(undefined).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<double>(undefined).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<std::string>(undefined).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<call>(undefined).ec == cbor::errc::incorrect_type);

    CHECK(the_read_of<cbor::undefined_t>(encoded(nullptr)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::undefined_t>(encoded(false)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::undefined_t>(encoded(true)).ec == cbor::errc::incorrect_type);
    CHECK(the_read_of<cbor::undefined_t>(encoded(std::uint8_t{23})).ec == cbor::errc::incorrect_type);
    // An empty map is what a struct with no member would be; the type must not be read as one.
    CHECK(the_read_of<cbor::undefined_t>(encoded(std::map<std::string, std::string>{})).ec == cbor::errc::incorrect_type);
}

// In a list by position, "not given" and "given as nothing" must be two different bytes on the wire.
TEST_CASE("undefined and null are two different items at two places of one struct")
{
    const call value{7, cbor::undefined, nullptr};
    std::vector<std::byte> of_structs;
    cbor::structs::encode(of_structs, value);
    const std::vector<std::byte> undefined = encoded(cbor::undefined);
    const std::vector<std::byte> null = encoded(nullptr);
    CHECK(undefined != null);
    CHECK(std::ranges::count(of_structs, undefined.front()) == 1);
    CHECK(std::ranges::count(of_structs, null.front()) == 1);
}

// A path reads the item as a decode does.
TEST_CASE("a path reads undefined in cbor::structs, and refuses it for another type")
{
    const call value{7, cbor::undefined, nullptr};
    std::vector<std::byte> of_structs;
    cbor::structs::encode(of_structs, value);
    cbor::undefined_t found;
    auto a = cbor::at_path<"$.not_given">(of_structs, found);
    CHECK(a);
    std::nullptr_t nothing{};
    auto c = cbor::at_path<"$.not_given">(of_structs, nothing);
    CHECK(c.ec == cbor::errc::incorrect_type);
}
