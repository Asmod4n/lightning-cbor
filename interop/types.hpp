// The C++ types and values of the interop cases, for interop/write.cpp and interop/read.cpp.
#ifndef INTEROP_TYPES_HPP
#define INTEROP_TYPES_HPP

#include <cbor/chrono.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <array>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

// A number that no integer of the compiler holds: 2^299 + 1, which has 38 bytes.
inline mpz_class number_of_300_bits()
{
    const unsigned greatest_bit = 299;
    return mpz_class{(mpz_class{1} << greatest_bit) + 1};
}

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;

struct rec {
    std::uint32_t id;
    std::string name;
    bool ok;
    std::optional<std::int16_t> extra;
    bool operator==(const rec &) const = default;
};
struct tagged_rec {
    std::uint32_t id;
    std::string name;
    bool operator==(const tagged_rec &) const = default;
};
// A class that is no aggregate: its description names its tag and its members.
struct described_rec {
    std::uint32_t id = 0;
    std::string name;
    described_rec() = default;
    described_rec(std::uint32_t id_of_the_record, std::string name_of_the_record)
        : id{id_of_the_record}, name{std::move(name_of_the_record)}
    {
    }
    bool operator==(const described_rec &) const = default;
};
CBOR_DEFINE_TYPE_MEMBERS(described_rec, 3602, id, name);
struct other_rec {
    double weight;
    bool operator==(const other_rec &) const = default;
};
enum class color : std::uint8_t { red, green, blue };
struct outer {
    std::vector<rec> a;
};
struct fixed_part {
    std::uint32_t cc;
    bool turbo;
    bool operator==(const fixed_part &) const = default;
};
struct schema_rec {
    std::uint16_t id;
    std::string name;
    fixed_part motor;
    std::vector<std::uint16_t> sizes;
    std::int64_t stamp;
    double price;
    color paint;
    std::chrono::sys_seconds built;
    std::chrono::year_month_day sold;
    std::optional<std::uint8_t> seats;
    std::vector<std::string> tags;
    bool operator==(const schema_rec &) const = default;
};
// The members of schema_rec in other containers: the bytes do not depend on the container.
struct schema_rec_of_a_deque_and_a_list {
    std::uint16_t id;
    std::string name;
    fixed_part motor;
    std::deque<std::uint16_t> sizes;
    std::int64_t stamp;
    double price;
    color paint;
    std::chrono::sys_seconds built;
    std::chrono::year_month_day sold;
    std::optional<std::uint8_t> seats;
    std::list<std::string> tags;
};
struct schema_rec_of_spans {
    std::uint16_t id;
    std::string name;
    fixed_part motor;
    std::span<const std::uint16_t> sizes;
    std::int64_t stamp;
    double price;
    color paint;
    std::chrono::sys_seconds built;
    std::chrono::year_month_day sold;
    std::optional<std::uint8_t> seats;
    std::span<const std::string> tags;
};
// The times and durations of RFC 9581 in cbor::schema, each with a fixed width.
struct schema_rec_of_times {
    std::chrono::sys_time<std::chrono::nanoseconds> fine;
    std::chrono::sys_time<std::chrono::milliseconds> coarse;
    std::chrono::microseconds lap;
    std::chrono::seconds whole;
};
// A byte string of fixed size in cbor::schema: 24 is the first count whose head has one byte of argument.
struct schema_key {
    std::uint16_t id;
    std::array<std::byte, 24> key;
    bool operator==(const schema_key &) const = default;
};
template <std::size_t N> constexpr std::array<std::byte, N> bytes_from_one_to()
{
    std::array<std::byte, N> made{};
    std::ranges::generate(made, [next = std::uint8_t{0}]() mutable { return std::byte{++next}; });
    return made;
}
// A value that the compiler knows: its item is made at compile time.
struct known_rec {
    std::string_view body;
    std::uint16_t info;
};
CBOR_DEFINE_TYPE(tagged_rec, 3601);
CBOR_DEFINE_TYPE(other_rec, 3604);
CBOR_DEFINE_TYPE(fixed_part, 3605);
CBOR_DEFINE_TYPE(schema_rec, 3603);
CBOR_DEFINE_TYPE(schema_rec_of_a_deque_and_a_list, 3603);
CBOR_DEFINE_TYPE(schema_rec_of_spans, 3603);
CBOR_DEFINE_TYPE(schema_rec_of_times, 3607);
CBOR_DEFINE_TYPE(schema_key, 3608);

// A struct as the array of its elements, with an optional tag, and an element with the tag of its entry.
struct elements_rec {
    std::uint32_t id;
    std::string name;
    bool operator==(const elements_rec &) const = default;
};
CBOR_DEFINE_TYPE_ELEMENTS(elements_rec, cbor::optional_tag{3609}, id, (name, 3610));
// An array with no tag whose empty element is null in its place.
struct detached_rec {
    std::optional<std::string> payload;
    std::uint32_t id;
    bool operator==(const detached_rec &) const = default;
};
CBOR_DEFINE_TYPE_ELEMENTS(detached_rec, cbor::untagged, payload, id);
// A map with no tag: one member with the tag of its entry, and one whose type loses its tag.
struct entries_rec {
    std::uint32_t id;
    tagged_rec inner;
    bool operator==(const entries_rec &) const = default;
};
CBOR_DEFINE_TYPE_MEMBERS(entries_rec, cbor::untagged, (id, 3611), (inner, cbor::untagged));

inline constexpr known_rec a_known_rec{"hello world", 16};
using label = cbor::tagged_item<std::string, 3602>;
using mixed_item = std::variant<std::uint64_t, std::int64_t, std::string, std::vector<std::byte>, double, bool, std::nullptr_t>;
inline const std::vector<mixed_item> a_mixed_array{std::uint64_t{1}, std::int64_t{-1}, std::string{"a"}, std::vector<std::byte>{std::byte{1}},
                                                   1.5, true, nullptr};
using std::chrono::year, std::chrono::month, std::chrono::day;

inline const schema_rec a_schema_rec{7, "a name", {1600, true}, {1, 2, 300}, -9, 1.5, color::blue,
                              std::chrono::sys_seconds{std::chrono::seconds{1363896240}}, year{1980} / month{12} / day{8},
                              std::nullopt, {"x", "yz"}};


#endif
