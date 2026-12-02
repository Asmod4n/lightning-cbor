#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace
{

// A value for a data item whose shape the program does not know. The user writes this type; the library has
// no type of its own. Its texts are views, so it must not outlive the bytes that it was read from. Its byte
// strings are copies, and a key is an integer or a text, because a key of a std::map needs an order.
struct item;
using array = std::vector<item>;
using key = std::variant<std::uint64_t, std::string_view>;
using map = std::map<key, item>;
struct item : std::variant<std::nullptr_t, bool, std::uint64_t, std::int64_t, double, std::string_view,
                           std::vector<std::byte>, array, map> {
    using variant::variant;
    // The comparison of a std::variant asks each alternative, and two alternatives hold an item again. This
    // declaration ends that circle.
    bool operator==(const item &other) const;
};
bool item::operator==(const item &other) const
{
    return static_cast<const variant &>(*this) == static_cast<const variant &>(other);
}

// The compiler runs the read of a nested value and every cut of its bytes: no cut reads outside the bytes.
constexpr bool a_nested_value_comes_back_and_every_cut_fails()
{
    using row = std::variant<std::uint64_t, std::string>;
    const std::vector<std::vector<row>> value{{row{std::uint64_t{1}}, row{std::string{"cc"}}}, {}, {row{std::uint64_t{2}}}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, value);
    std::vector<std::vector<row>> decoded;
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || decoded != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::vector<std::vector<row>> cut = value;
        auto failed = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || !cut.empty())
            return false;
    }
    return true;
}
static_assert(a_nested_value_comes_back_and_every_cut_fails());

template <class... F> struct overloaded : F... {
    using F::operator()...;
};

// The walk that a user writes for a value of unknown shape. It gives the text that RFC 8949 section 8 calls
// diagnostic notation, for the subset that the examples below use, so the expectation is the RFC's own text.
void write_in_diagnostic_notation(const item &value, std::string &out)
{
    value.visit(overloaded{
        [&](std::nullptr_t) { out += "null"; },
        [&](bool flag) { out += flag ? "true" : "false"; },
        [&](std::uint64_t number) { out += std::to_string(number); },
        [&](std::int64_t number) { out += std::to_string(number); },
        [&](double) { out += "a floating-point number"; },
        [&](std::string_view text) { (out += '"') += text, out += '"'; },
        [&](const std::vector<std::byte> &) { out += "a byte string"; },
        [&](const array &elements) {
            out += '[';
            for (const item &element : elements) {
                write_in_diagnostic_notation(element, out);
                out += ", ";
            }
            if (!elements.empty())
                out.resize(out.size() - 2);
            out += ']';
        },
        [&](const map &pairs) {
            out += '{';
            for (const auto &[name, mapped] : pairs) {
                std::visit([&](const auto &alternative) { write_in_diagnostic_notation(item{alternative}, out); }, name);
                out += ": ";
                write_in_diagnostic_notation(mapped, out);
                out += ", ";
            }
            if (!pairs.empty())
                out.resize(out.size() - 2);
            out += '}';
        },
    });
}

}

// These examples of RFC 8949 Appendix A are arrays and maps of integers, texts and each other. The program
// reads each one with no knowledge of its shape, walks it, and must get the text of the RFC back. A std::map
// orders its keys, and the keys of these examples already stand in that order.
TEST_CASE("a value of unknown shape reads the arrays and maps of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        const std::string &d = row.diagnostic;
        const bool is_a_container = d.starts_with('[') || d.starts_with('{');
        if (!is_a_container || d.find('_') != std::string::npos)
            continue;
        ++rows;
        CAPTURE(d);
        item value;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(r.offset == row.encoded.size());
        std::string walked;
        write_in_diagnostic_notation(value, walked);
        CHECK(walked == d);

        std::vector<std::byte> written;
        cbor::structs::encode(written, value);
        item again;
        auto second = cbor::structs::decode(written, again);
        CHECK(second);
        CHECK(again == value);
    }
    // [], [1, 2, 3], [1, [2, 3], [4, 5]], the array of 25 integers, {}, {1: 2, 3: 4}, {"a": 1, "b": [2, 3]},
    // ["a", {"b": "c"}] and the map of five texts.
    CHECK(rows == 9);
}

// A map of the wire may hold a key twice. A std::map cannot, and the declaration says that this is an error
// and not a silent choice of one of the two values.
TEST_CASE("a key that comes twice is an error at the place of the second key")
{
    std::vector<std::byte> one_pair;
    cbor::structs::encode(one_pair, std::map<std::string, bool>{{"a", true}});
    std::vector<std::byte> same_pair_twice;
    cbor::structs::encode(same_pair_twice, std::map<std::string, bool>{{"a", true}, {"b", true}});
    // The second pair is replaced by a copy of the first, so the head still says two pairs.
    const std::size_t size_of_the_head = 1;
    const std::size_t size_of_a_pair = one_pair.size() - size_of_the_head;
    std::ranges::copy(std::span{one_pair}.subspan(size_of_the_head),
                      same_pair_twice.begin() + static_cast<std::ptrdiff_t>(size_of_the_head + size_of_a_pair));

    std::map<std::string, bool> value{{"set before the call", false}};
    auto r = cbor::structs::decode(same_pair_twice, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::duplicate_key);
    CHECK(r.offset == size_of_the_head + size_of_a_pair);
    CHECK(value.empty());
}

// The result names the place of an error inside a nested value, so that a user finds it in the bytes.
TEST_CASE("an error inside a nested value is reported at its own place")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::vector<std::vector<std::string>>{{"a", "b"}, {"c"}});
    std::vector<std::byte> number;
    cbor::structs::encode(number, std::uint8_t{200});
    // The text "c" is replaced by an integer of the same size: one head and one byte.
    std::ranges::copy(number, encoded.end() - static_cast<std::ptrdiff_t>(number.size()));

    std::vector<std::vector<std::string>> value;
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == encoded.size() - number.size());
    CHECK(value.empty());
}

// A deep nesting in the input must end as an error and not as a stack that overflows. Each level is one byte:
// an array of one element.
TEST_CASE("a nesting that is too deep is an error")
{
    const std::size_t deeper_than_any_limit = 100000;
    std::vector<std::byte> one_array;
    cbor::structs::encode(one_array, array{item{nullptr}});
    const std::vector<std::byte> encoded(deeper_than_any_limit, one_array.front());
    item value;
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::nesting_too_deep);
    CHECK(value == item{});
}

// A variant takes the first alternative that holds the value, so a small integer and a large one, and a
// number of float width and one of double width, each reach the narrowest type.
TEST_CASE("a variant takes the first alternative that holds the value")
{
    using number = std::variant<std::uint8_t, std::int8_t, std::uint64_t, float, double, std::string>;
    const auto index_after_a_round_trip = [](const auto &written) {
        std::vector<std::byte> encoded;
        cbor::structs::encode(encoded, written);
        number value;
        auto r = cbor::structs::decode(encoded, value);
        REQUIRE(r);
        return value.index();
    };
    CHECK(index_after_a_round_trip(std::uint64_t{255}) == 0);
    CHECK(index_after_a_round_trip(std::int64_t{-1}) == 1);
    CHECK(index_after_a_round_trip(std::uint64_t{256}) == 2);
    CHECK(index_after_a_round_trip(1.5) == 3);
    CHECK(index_after_a_round_trip(1.1) == 4);
    CHECK(index_after_a_round_trip(std::string{"a"}) == 5);

    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, true);
    number value{std::string{"set before the call"}};
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(value.index() == 0);
}
