// cbor::schema writes a struct as an array with heads of a fixed width. The members of a fixed size stand
// first, then an entry of five bytes for each other member with the place where it starts, and then these
// members. The tables of the other test files send each type through cbor::schema too; this file holds what
// only a struct of cbor::schema has.
#include "ways.hpp"

#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif

namespace
{

struct nothing {
    bool operator==(const nothing &) const = default;
};
// The head of an array has one byte up to 23 members and two bytes from 24.
struct with_23 {
    std::uint8_t a = 1, b = 2, c = 3, d = 4, e = 5, f = 6, g = 7, h = 8, i = 9, j = 10, k = 11, l = 12,
                 m = 13, n = 14, o = 15, p = 16, q = 17, r = 18, s = 19, t = 20, u = 21, v = 22, w = 23;
    bool operator==(const with_23 &) const = default;
};
struct with_24 {
    std::uint8_t a = 1, b = 2, c = 3, d = 4, e = 5, f = 6, g = 7, h = 8, i = 9, j = 10, k = 11, l = 12,
                 m = 13, n = 14, o = 15, p = 16, q = 17, r = 18, s = 19, t = 20, u = 21, v = 22, w = 23;
    bool x = true;
    bool operator==(const with_24 &) const = default;
};
struct nested {
    with_23 before;
    with_24 after;
    std::int16_t end;
    bool operator==(const nested &) const = default;
};
struct two_texts {
    std::string first, second;
    bool operator==(const two_texts &) const = default;
};
struct one_text {
    std::string first;
    bool operator==(const one_text &) const = default;
};
struct with_a_large_array {
    std::uint32_t id = 0;
    std::array<std::byte, 40000> data{};
    std::uint16_t end = 0;
    bool operator==(const with_a_large_array &) const = default;
};
// Members of every size in an order that is not the order of the wire.
struct mixed {
    std::string name;
    std::uint16_t number;
    std::vector<two_texts> texts;
    nested inside;
    std::optional<two_texts> maybe;
    double last;
    bool operator==(const mixed &) const = default;
};

template <class Number> struct before_a_number {
    std::uint8_t before;
    Number number;
    bool operator==(const before_a_number &) const = default;
};
template <class Number> struct text_before_a_number {
    std::string text;
    Number number;
    bool operator==(const text_before_a_number &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(nothing, 2201);
CBOR_DEFINE_TYPE(with_23, 2202);
CBOR_DEFINE_TYPE(with_24, 2203);
CBOR_DEFINE_TYPE(nested, 2204);
CBOR_DEFINE_TYPE(two_texts, 2205);
CBOR_DEFINE_TYPE(one_text, 2205);
CBOR_DEFINE_TYPE(mixed, 2206);
CBOR_DEFINE_TYPE(with_a_large_array, 2207);
template <class Number> struct cbor::describe_members<before_a_number<Number>> {
    static constexpr std::uint64_t tag{2207};
};
template <class Number> struct cbor::describe_members<text_before_a_number<Number>> {
    static constexpr std::uint64_t tag{2208};
};
namespace
{

using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::every_way;
using ways::every_way_but_replace;
using ways::schema_message;
using ways::schema_refuses;
constexpr std::size_t size_of_a_tag = 3;
constexpr std::size_t size_of_an_entry = 5;

static_assert(ways::holds_at_compile_time(before_a_number<std::int16_t>{1, -2}));
static_assert(ways::holds_at_compile_time(one_text{"a"}));

// A uint32 and an int32 have the same width, so `large` has the bytes of Signed up to the number that is too
// large. That number starts one byte before the first byte in which it differs from the small one.
template <class Signed, class Unsigned>
void a_number_out_of_range_is_refused(const Unsigned &small, const Unsigned &large,
                                      std::source_location row = std::source_location::current())
{
    const bytes good = schema_message(small);
    const bytes wrong = schema_message(large);
    const auto first_difference = std::ranges::mismatch(good, wrong).in1 - good.begin();
    decltype(ways::in_a_struct(Signed{})) read{};
    CHECK(cbor::schema::decode(good, read));
    schema_refuses<Signed>(wrong, errc::result_out_of_range, static_cast<std::size_t>(first_difference) - 1,
                           errc{}, row);
}

} // namespace

TEST_CASE("a struct of each count of members and of members of each size comes back")
{
    CHECK(ways::encoded_by_schema(nothing{}).size() == size_of_a_tag + 1);
    CHECK(ways::encoded_by_schema(with_23{}).size() == size_of_a_tag + 1 + 23 * 2);
    CHECK(ways::encoded_by_schema(with_24{}).size() == size_of_a_tag + 2 + 23 * 2 + 1);
    CHECK(ways::fault_of_schema(nothing{}, nothing{}).way == nullptr);
    every_way(nested{{}, {}, -2});
    const mixed value{"a name", 515, {{"a", "bc"}, {"", ""}}, {{}, {}, -2}, two_texts{"d", ""}, 1.5};
    every_way_but_replace(value);
    every_way_but_replace(mixed{}, value);
#if defined(__STDCPP_FLOAT16_T__)
    using half = std::float16_t;
    using halves = std::vector<half>;
    const half nan = std::bit_cast<half>(std::uint16_t{0xfe05});
    CHECK(ways::fault_of_schema(1.5F16, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(nan, 0.0F16).way == nullptr);
    CHECK(ways::fault_of_schema(std::array<half, 2>{-0.25F16, 65504.0F16}, {}).way == nullptr);
    CHECK(ways::fault_of_schema(halves{0.0F16, -65504.0F16}, {}).way == nullptr);
    CHECK(ways::schema_item(1.5F16) == ways::encoded(1.5));
#endif
}

TEST_CASE_TEMPLATE("the bytes stand in a vector of each type of byte", B, char, unsigned char, std::byte)
{
    using value_type = std::tuple<mixed, std::map<std::string, std::uint16_t>,
                                  std::variant<std::string, double>, std::vector<nested>>;
    const auto value =
        ways::in_a_struct(value_type{{"a name", 515, {{"a", "bc"}}, {}, {}, 1.5}, {{"a", 7}}, 2.5, {{}, {}}});
    std::vector<B> of_schema, of_structs;
    cbor::schema::encode(of_schema, value);
    cbor::structs::encode(of_structs, value);
    CHECK(std::ranges::equal(std::as_bytes(std::span{of_schema}), ways::encoded_by_schema(value)));
    CHECK(std::ranges::equal(std::as_bytes(std::span{of_structs}), ways::encoded(value)));
    auto read = ways::in_a_struct(value_type{});
    CHECK(cbor::schema::decode(of_schema, read));
    CHECK(read.item == value.item);
    read = {};
    CHECK(cbor::structs::decode(of_structs, read));
    CHECK(read.item == value.item);
}

// The message is CBOR that every reader takes: here the reader of cbor::structs reads it as the arrays that
// it is.
TEST_CASE("a struct with a large array of bytes comes back, and a wrong byte of its heads is refused")
{
    // The read compares the layout in words. An expression over every word of this struct is deeper than the
    // limit of a compiler.
    const auto value = std::make_unique<with_a_large_array>();
    value->id = 7;
    value->data.front() = std::byte{1};
    value->data.back() = std::byte{2};
    value->end = 9;
    const bytes message = ways::encoded_by_schema(*value);
    const auto read = std::make_unique<with_a_large_array>();
    CHECK(cbor::schema::decode(message, *read));
    CHECK(*read == *value);
    const std::size_t size_of_the_last_member = 1 + sizeof(value->end);
    const std::size_t place_of_the_last_head = message.size() - size_of_the_last_member;
    const auto refused =
        cbor::schema::decode(ways::changed(message, place_of_the_last_head, ways::encoded(false)), *read);
    CHECK(refused.ec == errc::incorrect_type);
    CHECK(refused.offset == place_of_the_last_head);
}

TEST_CASE("the message of cbor::schema is a tagged array with a table of the places")
{
    using table = std::pair<std::uint32_t, std::uint32_t>;
    using texts = std::pair<std::string, std::string>;
    using on_the_wire =
        std::tuple<int, int, std::uint32_t, std::uint32_t, std::pair<table, texts>, std::string>;
    const bytes message = schema_message(std::vector<std::string>{"a", "bc"});
    cbor::tagged_item<on_the_wire, 2001> read;
    REQUIRE(cbor::structs::decode(message, read));
    // A place counts from the first byte of the struct or of the pair that holds the table. A text has a head
    // of five bytes.
    const std::uint32_t place_of_the_item = 3 + 1 + 2 + 2 + 2 * 5;
    const std::uint32_t place_of_the_first_text = 1 + 5 + 2 * 5 + 5;
    const std::uint32_t size_of_the_texts = 6 + 7;
    CHECK(read.content == on_the_wire{1,
                                      3,
                                      place_of_the_item,
                                      place_of_the_item + place_of_the_first_text + size_of_the_texts,
                                      {{place_of_the_first_text, place_of_the_first_text + 6}, {"a", "bc"}},
                                      "text"});
}

TEST_CASE("a number that the type does not hold is refused at its place inside each shape")
{
    using u = std::uint32_t;
    using i = std::int32_t;
    const u large = 4000000000U;
    a_number_out_of_range_is_refused<before_a_number<i>>(before_a_number<u>{1, 5},
                                                         before_a_number<u>{1, large});
    a_number_out_of_range_is_refused<text_before_a_number<i>>(text_before_a_number<u>{"a", 5},
                                                              text_before_a_number<u>{"a", large});
    a_number_out_of_range_is_refused<text_before_a_number<before_a_number<i>>>(
        text_before_a_number<before_a_number<u>>{"a", {1, 5}},
        text_before_a_number<before_a_number<u>>{"a", {1, large}});
    a_number_out_of_range_is_refused<std::vector<before_a_number<i>>>(
        std::vector<before_a_number<u>>{{1, 5}, {2, 5}}, std::vector<before_a_number<u>>{{1, 5}, {2, large}});
    a_number_out_of_range_is_refused<std::vector<text_before_a_number<i>>>(
        std::vector<text_before_a_number<u>>{{"a", 5}, {"bc", 5}},
        std::vector<text_before_a_number<u>>{{"a", 5}, {"bc", large}});
    a_number_out_of_range_is_refused<std::array<text_before_a_number<i>, 2>>(
        std::array<text_before_a_number<u>, 2>{{{"a", 5}, {"bc", 5}}},
        std::array<text_before_a_number<u>, 2>{{{"a", 5}, {"bc", large}}});
    a_number_out_of_range_is_refused<std::optional<i>>(std::optional<u>{5}, std::optional<u>{large});
    a_number_out_of_range_is_refused<std::optional<text_before_a_number<i>>>(
        std::optional<text_before_a_number<u>>{{"a", 5}},
        std::optional<text_before_a_number<u>>{{"a", large}});
    a_number_out_of_range_is_refused<std::variant<std::string, i>>(std::variant<std::string, u>{u{5}},
                                                                   std::variant<std::string, u>{large});
    a_number_out_of_range_is_refused<std::map<std::string, i>>(
        std::map<std::string, u>{{"a", 5}, {"b", 5}}, std::map<std::string, u>{{"a", 5}, {"b", large}});
    a_number_out_of_range_is_refused<std::map<std::uint16_t, i>>(
        std::map<std::uint16_t, u>{{1, 5}, {2, 5}}, std::map<std::uint16_t, u>{{1, 5}, {2, large}});
    a_number_out_of_range_is_refused<cbor::tagged_item<i, 40000>>(cbor::tagged_item<u, 40000>{5},
                                                                  cbor::tagged_item<u, 40000>{large});
    a_number_out_of_range_is_refused<std::tuple<std::string, i, std::string>>(
        std::tuple<std::string, u, std::string>{"a", 5, "b"},
        std::tuple<std::string, u, std::string>{"a", large, "b"});
}

TEST_CASE("a struct with another head, another count or a wrong table is refused")
{
    const bytes of_true = ways::encoded(true);
    const std::size_t place = ways::place_in_the_struct<two_texts>;
    const std::size_t place_of_the_array = place + size_of_a_tag;
    const std::size_t place_of_the_second_entry = place_of_the_array + 1 + size_of_an_entry;
    const bytes message = schema_message(two_texts{"xx", "y"});
    const bytes shorter = schema_message(two_texts{"x", "y"});
    schema_refuses<two_texts>(changed(message, place, of_true), errc::incorrect_type, place);
    schema_refuses<two_texts>(schema_message(one_text{"a text of some length"}), errc::incorrect_type,
                              place_of_the_array, errc::incorrect_type);
    schema_refuses<two_texts>(changed(message, place_of_the_second_entry, of_true), errc::incorrect_type,
                              place_of_the_second_entry);
    // An entry that names a place before the end of the first text. The unverified read refuses it too.
    const auto wrong_entry = std::span{shorter}.subspan(place_of_the_second_entry, size_of_an_entry);
    schema_refuses<two_texts>(
        changed(message, place_of_the_second_entry, bytes(wrong_entry.begin(), wrong_entry.end())),
        errc::incorrect_type, place_of_the_second_entry, errc::incorrect_type);
    // A path to the one member follows the wrong entry and stays inside the bytes.
    using root = decltype(ways::in_a_struct(two_texts{}));
    const bytes wrong =
        changed(message, place_of_the_second_entry, bytes(wrong_entry.begin(), wrong_entry.end()));
    std::string text = "before";
    CHECK(cbor::schema::at_path<"$.item.second", root>(wrong, text).ec == errc::incorrect_type);
    CHECK(text.empty());
    CHECK(cbor::schema::unverified_at_path<"$.item.second", root>(wrong, text).ec == errc::unexpected_end);
    CHECK(text.empty());

    schema_refuses<std::pair<int, int>>(schema_message(std::tuple<int, int, int>{1, 2, 3}),
                                        errc::incorrect_type, ways::place_in_the_struct<int>);
}

// 65537 views of one text of 65536 bytes are more than 2^32 bytes on the wire and take one megabyte of
// memory.
TEST_CASE("encode throws for an item of more bytes than a uint32 counts, and leaves the vector as it was")
{
    const std::string one(65536, 'x');
    const auto value = ways::in_a_struct(std::vector<std::string_view>(65537, std::string_view{one}));
    const bytes before = ways::encoded(std::string{"before"});
    bytes grown = before;
    CHECK_THROWS_AS(cbor::schema::encode(grown, value), std::length_error);
    CHECK(grown == before);
    std::array<std::byte, 64> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::schema::encode(fixed, value), std::length_error);
}
