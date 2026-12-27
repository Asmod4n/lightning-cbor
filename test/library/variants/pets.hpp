#pragma once
// A std::variant in cbor::structs is the item of its alternative and nothing more. The read selects the
// alternative by the tag of the item, or by its head where the alternative has no tag. In cbor::schema a
// variant of tagged alternatives is that item too, and every other variant is an array of two: the index of
// the alternative and its item.
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <variant>

namespace
{

// The heads of the tags have one, three, five and nine bytes.
struct snail {
    std::int64_t speed = 0;
    bool operator==(const snail &) const = default;
};
struct dog {
    std::string name;
    std::int64_t legs = 0;
    bool operator==(const dog &) const = default;
};
struct cat {
    std::string name;
    bool sleeps = false;
    bool operator==(const cat &) const = default;
};
struct bird {
    std::string song;
    bool operator==(const bird &) const = default;
};
struct fish {
    std::uint8_t fins = 0;
    bool operator==(const fish &) const = default;
};
using code = cbor::tagged_item<std::string, 3103>;
using pet = std::variant<dog, cat, fish, bird, snail, code>;

struct owner {
    std::string name;
    pet first;
    std::vector<pet> others;
    std::map<std::uint8_t, pet> by_number;
    std::optional<pet> guest;
    bool operator==(const owner &) const = default;
};
struct size {
    std::int64_t width = 0;
    std::int64_t height = 0;
    bool operator==(const size &) const = default;
};
enum class colour : std::uint8_t { red = 1, blue = 200 };

// Alternatives that come with a tag or with none.
struct any_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool operator==(const any_point &) const = default;
};
struct plain_point {
    std::int32_t x = 0;
    std::int32_t y = 0;
};
struct array_of_two {
    std::uint8_t a = 0;
    std::uint8_t b = 0;
    bool operator==(const array_of_two &) const = default;
};
struct array_of_three {
    std::string a, b, c;
    bool operator==(const array_of_three &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(snail, 31);
CBOR_DEFINE_TYPE(dog, 3101);
CBOR_DEFINE_TYPE(cat, 3102);
CBOR_DEFINE_TYPE(bird, 70000);
CBOR_DEFINE_TYPE(fish, std::numeric_limits<std::uint64_t>::max() - 1);
CBOR_DEFINE_TYPE(owner, 3104);
CBOR_DEFINE_TYPE(colour, 3105);
CBOR_DEFINE_TYPE(any_point, cbor::optional_tag{3106});
CBOR_DEFINE_TYPE_ELEMENTS(array_of_two, cbor::untagged, a, b);
CBOR_DEFINE_TYPE_ELEMENTS(array_of_three, cbor::optional_tag{3107}, a, b, c);
namespace
{

using cbor::errc;
using cbor::tagged_item;
using ways::bytes;
using ways::encoded;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
constexpr std::size_t size_of_a_tag = 3;

} // namespace
