// A struct of cbor::structs is a map with the names of its members as keys, or an array of its members where
// CBOR_DEFINE_TYPE_ELEMENTS describes it. In cbor::schema both are the same array. A description gives a tag
// to a struct, to an enumeration and to a member (RFC 8949, section 3.4).
#pragma once
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{

struct engine {
    std::uint32_t cc;
    std::string fuel;
    bool turbo;
    bool operator==(const engine &) const = default;
};
struct car {
    std::string name;
    engine motor;
    std::optional<std::string> note;
    std::vector<std::string> tags;
    bool operator==(const car &) const = default;
};
struct every_scalar {
    std::uint64_t a;
    std::int8_t b;
    std::int64_t c;
    bool d;
    std::nullptr_t e;
    float f;
    double g;
    bool operator==(const every_scalar &) const = default;
};
struct only_b {
    std::string b;
    bool operator==(const only_b &) const = default;
};
struct views {
    std::string_view text;
    std::span<const std::byte> bytes;
};

// Structs with a tag that must come, with an optional tag and with none.
struct point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const point &) const = default;
};
struct any_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const any_point &) const = default;
};
struct plain_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const plain_point &) const = default;
};
struct shape {
    point origin;
    std::vector<point> corners;
    std::map<std::string, point> named;
    std::optional<point> centre;
    bool operator==(const shape &) const = default;
};
enum class colour : std::uint8_t { red = 1, green = 2, blue = 200 };
enum class level : std::int16_t { low = -5, high = 300 };
enum class shade : std::uint8_t { light = 1, dark = 200 };
struct canvas {
    colour fill = colour::red;
    std::vector<colour> palette;
    std::optional<colour> border;
    bool operator==(const canvas &) const = default;
};

// Each member of `message` has an entry with a tag. `message_by_hand` writes the same tags as a
// cbor::tagged_item.
struct part {
    std::string text;
    bool operator==(const part &) const = default;
};
struct message {
    std::uint32_t id = 0;
    part inner;
    std::optional<std::string> note;
    part bare;
    colour hue = colour::red;
    std::string plain;
    bool operator==(const message &) const = default;
};
template <class Id, class Note> struct message_by_hand {
    Id id;
    cbor::tagged_item<cbor::tagged_item<std::map<std::string, std::string>, 3730>, 3733> inner;
    std::optional<Note> note;
    std::map<std::string, std::string> bare;
    std::uint8_t hue = 0;
    std::string plain;
};
// The least size of this struct counts no tag that cbor::untagged takes away.
struct small {
    part empty;
    std::uint8_t zero = 0;
    bool operator==(const small &) const = default;
};

// COSE_Sign1 of RFC 9052, section 4.2, comes with tag 18 or with no tag. The Sig_structure of section 4.4 has
// no tag.
struct cose_sign1 {
    ways::bytes protected_header;
    std::map<std::int64_t, ways::bytes> unprotected_header;
    std::optional<ways::bytes> payload;
    ways::bytes signature;
    bool operator==(const cose_sign1 &) const = default;
};
struct sig_structure {
    std::string context;
    ways::bytes body_protected;
    ways::bytes external_aad;
    ways::bytes payload;
    bool operator==(const sig_structure &) const = default;
};
struct in_another_order {
    std::uint32_t first = 0;
    std::string second;
    bool operator==(const in_another_order &) const = default;
};
struct signed_message {
    std::optional<ways::bytes> payload;
    part header;
    bool operator==(const signed_message &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(point, 1703);
CBOR_DEFINE_TYPE(any_point, cbor::optional_tag{3701});
CBOR_DEFINE_TYPE(shape, 70000);
CBOR_DEFINE_TYPE(colour, 3501);
CBOR_DEFINE_TYPE(level, 70001);
CBOR_DEFINE_TYPE(shade, cbor::optional_tag{3702});
CBOR_DEFINE_TYPE(canvas, 3503);
CBOR_DEFINE_TYPE(part, 3730);
CBOR_DEFINE_TYPE_MEMBERS(message, 3735, (id, 3732), (inner, 3733), (note, cbor::optional_tag{3734}),
                         (bare, cbor::untagged), (hue, cbor::untagged), plain);
template <class Id, class Note> struct cbor::describe_members<message_by_hand<Id, Note>> {
    static constexpr std::uint64_t tag{3735};
};
CBOR_DEFINE_TYPE_MEMBERS(small, cbor::untagged, (empty, cbor::untagged), (zero, 3737));
CBOR_DEFINE_TYPE_ELEMENTS(cose_sign1, cbor::optional_tag{18}, protected_header, unprotected_header, payload,
                          signature);
CBOR_DEFINE_TYPE_ELEMENTS(sig_structure, cbor::untagged, context, body_protected, external_aad, payload);
CBOR_DEFINE_TYPE_ELEMENTS(in_another_order, 3720, second, first);
CBOR_DEFINE_TYPE_ELEMENTS(signed_message, cbor::untagged, (payload, 3736), (header, cbor::untagged));
namespace
{

using cbor::errc;
using cbor::tagged_item;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using map_of_texts = std::map<std::string, std::string>;
using map_of_numbers = std::map<std::string, std::int32_t>;
constexpr std::size_t size_of_a_tag = 3;

// The head of a map of so many pairs: one byte up to 23 pairs, and five bytes from 65536 (RFC 8949, section
// 3).
inline bytes head_of_a_map(std::size_t pairs)
{
    std::map<std::size_t, bool> value;
    for (std::size_t i = 0; i < pairs; ++i)
        value.emplace(i, false);
    return ways::the_first(pairs < 24 ? 1 : 5, encoded(value));
}

} // namespace
