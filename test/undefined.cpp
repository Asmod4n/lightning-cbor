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

struct holds_every_place {
    std::tuple<std::uint8_t, cbor::undefined_t, std::nullptr_t> by_position;
    std::vector<cbor::undefined_t> many;
    std::optional<cbor::undefined_t> maybe;
    std::variant<cbor::undefined_t, std::uint8_t> either;
    constexpr bool operator==(const holds_every_place &) const = default;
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

template <class T> constexpr bool it_comes_back_in_cbor_schema_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    T checked{}, trusted{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, trusted);
    if (!first || !second || first.offset != encoded.size() || !(checked == value) || !(trusted == value))
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        T cut{};
        auto a = cbor::schema::decode(std::span{encoded}.first(kept), cut);
        auto b = cbor::schema::unverified_decode(std::span{encoded}.first(kept), cut);
        if (a || b)
            return false;
    }
    return true;
}

}
CBOR_DEFINE_TYPE_MEMBERS(call, 2001);
CBOR_DEFINE_TYPE_MEMBERS(holds_every_place, 2001);
namespace
{

static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(cbor::undefined));
static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(call{7, cbor::undefined, nullptr}));
static_assert([] {
    std::vector<cbor::undefined_t> many(3);
    return it_comes_back_in_cbor_structs_and_every_cut_fails(many);
}());
static_assert(it_comes_back_in_cbor_schema_and_every_cut_fails(call{7, cbor::undefined, nullptr}));

// The type is no struct, though it is an aggregate class: a struct is a map, and undefined is one byte. So it
// names no tag and a cbor::tagged_item holds it.
static_assert(it_comes_back_in_cbor_structs_and_every_cut_fails(cbor::tagged_item<1705, cbor::undefined_t>{}));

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
    std::vector<std::byte> of_structs, of_schema;
    cbor::structs::encode(of_structs, value);
    cbor::schema::encode(of_schema, value);
    const std::vector<std::byte> undefined = encoded(cbor::undefined);
    const std::vector<std::byte> null = encoded(nullptr);
    CHECK(undefined != null);
    CHECK(std::ranges::count(of_structs, undefined.front()) == 1);
    CHECK(std::ranges::count(of_schema, undefined.front()) == 1);
    CHECK(of_schema.back() == null.front());
    CHECK(*std::prev(of_schema.end(), 2) == undefined.front());
}

// cbor::schema takes the type at every place where it takes null: in a tuple, a vector, an optional, whose
// null is another byte than its value, and a variant.
TEST_CASE("cbor::schema reads and writes undefined in a tuple, a vector, an optional and a variant")
{
    for (const holds_every_place &value :
         {holds_every_place{{1, cbor::undefined, nullptr}, std::vector<cbor::undefined_t>(2), cbor::undefined, cbor::undefined},
          holds_every_place{{2, cbor::undefined, nullptr}, {}, std::nullopt, std::uint8_t{9}}}) {
        CHECK(it_comes_back_in_cbor_schema_and_every_cut_fails(value));
    }
}

// A path reads the item as a decode does.
TEST_CASE("a path reads undefined in cbor::structs and in cbor::schema, and refuses it for another type")
{
    const call value{7, cbor::undefined, nullptr};
    std::vector<std::byte> of_structs, of_schema;
    cbor::structs::encode(of_structs, value);
    cbor::schema::encode(of_schema, value);
    cbor::undefined_t found;
    auto a = cbor::at_path<"$.not_given">(of_structs, found);
    auto b = cbor::schema::at_path<call, "$.not_given">(of_schema, found);
    CHECK(a);
    CHECK(b);
    std::nullptr_t nothing{};
    auto c = cbor::at_path<"$.not_given">(of_structs, nothing);
    CHECK(c.ec == cbor::errc::incorrect_type);
}
