#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct engine {
    std::uint32_t cc;
    std::string_view fuel;
    bool turbo;
    constexpr bool operator==(const engine &) const = default;
};

struct car {
    std::string_view name;
    engine motor;
    std::optional<std::string_view> note;
    std::vector<std::string_view> tags;
    constexpr bool operator==(const car &) const = default;
};

// The members stand in the reverse of the order of their keys, so a write in the order of the members would
// not give the bytes of the RFC.
struct five_texts {
    std::string_view e, d, c, b, a;
};

struct only_c {
    std::string_view c;
};

struct with_a_key_that_is_missing {
    std::string_view a;
    std::string_view z;
};

struct b_is_a_text {
    std::string_view b;
};

// The compiler runs the round trip of a nested struct and every cut of its bytes. No cut reads outside the
// bytes, or the static_assert would not be a constant expression.
constexpr bool a_struct_comes_back_and_every_cut_fails()
{
    // g++-16 refuses a const object here: it reports a write to a const std::vector while it builds the
    // member at compile time.
    car value{"a car", {1600, "petrol", true}, std::nullopt, {"red", "fast"}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, value);
    car decoded{};
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || decoded != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        car cut = value;
        auto failed = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || cut != car{})
            return false;
    }
    return true;
}
static_assert(a_struct_comes_back_and_every_cut_fails());

const example &the_example(std::string_view diagnostic)
{
    static const std::vector<example> examples = examples_of_appendix_a();
    for (const example &row : examples)
        if (row.diagnostic == diagnostic)
            return row;
    FAIL("RFC 8949 Appendix A has no example ", diagnostic);
    return examples.front();
}

const std::string_view map_of_five = "{\"a\": \"A\", \"b\": \"B\", \"c\": \"C\", \"d\": \"D\", \"e\": \"E\"}";

}

// The map of five texts of RFC 8949 Appendix A is a struct of five members. The read maps each key to the
// member of that name. The write must give the bytes of the RFC, so the keys must come out in the order of
// section 4.2.1 and not in the order of the members.
TEST_CASE("a struct reads and writes the map of five texts of RFC 8949 Appendix A")
{
    const example &row = the_example(map_of_five);
    five_texts value{};
    auto r = cbor::structs::decode(row.encoded, value);
    CHECK(r);
    CHECK(r.offset == row.encoded.size());
    CHECK(value.a == "A");
    CHECK(value.c == "C");
    CHECK(value.e == "E");

    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    CHECK(written == row.encoded);
}

// The declaration says what a read does with a key that no member has, with a member that no key has, and
// with a key that comes twice.
TEST_CASE("a struct ignores an unknown key and refuses a missing and a repeated one")
{
    const example &row = the_example(map_of_five);

    SUBCASE("a key that no member has is skipped")
    {
        only_c value{};
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(value.c == "C");
    }
    SUBCASE("a member that no key has is an error at the map")
    {
        with_a_key_that_is_missing value{"set before the call", "set before the call"};
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::key_not_found);
        CHECK(r.offset == 0);
        CHECK(value.a.empty());
    }
    SUBCASE("a key that comes twice is an error at the second key")
    {
        std::vector<std::byte> twice;
        cbor::structs::encode(twice, std::map<std::string_view, std::string_view>{{"c", "C"}, {"d", "D"}});
        // Each pair is four bytes: a head and one byte for the key and for the value. The second pair
        // becomes a copy of the first, so the head still says two pairs.
        const std::size_t size_of_the_head = 1;
        const std::size_t size_of_a_pair = 4;
        std::ranges::copy(std::span{twice}.subspan(size_of_the_head, size_of_a_pair),
                          twice.begin() + static_cast<std::ptrdiff_t>(size_of_the_head + size_of_a_pair));
        only_c value{};
        auto r = cbor::structs::decode(twice, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::duplicate_key);
        CHECK(r.offset == size_of_the_head + size_of_a_pair);
    }
    SUBCASE("an error inside a member is reported at the member")
    {
        const example &b_is_an_array = the_example("{\"a\": 1, \"b\": [2, 3]}");
        b_is_a_text value{};
        auto r = cbor::structs::decode(b_is_an_array.encoded, value);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
        // The array is the last item: its head and two integers of one byte.
        CHECK(r.offset == b_is_an_array.encoded.size() - 3);
    }
}

// A member that is a std::optional may be absent on the wire, and an empty one is not written.
TEST_CASE("an optional member may be absent and is not written when it is empty")
{
    const car with_a_note{"a car", {1600, "petrol", true}, "a note", {"red"}};
    car without_a_note = with_a_note;
    without_a_note.note.reset();

    std::vector<std::byte> longer;
    cbor::structs::encode(longer, with_a_note);
    std::vector<std::byte> shorter;
    cbor::structs::encode(shorter, without_a_note);
    CHECK(shorter.size() < longer.size());

    car first{};
    auto with = cbor::structs::decode(longer, first);
    CHECK(with);
    CHECK(first == with_a_note);
    car second = with_a_note;
    auto without = cbor::structs::decode(shorter, second);
    CHECK(without);
    CHECK(second == without_a_note);
}

// A path reads a struct as it reads any other value, and a path reaches into a struct that was written.
TEST_CASE("a path reads a struct and reaches a member of a written struct")
{
    const example &row = the_example("[\"a\", {\"b\": \"c\"}]");
    b_is_a_text inner{};
    auto whole = cbor::path_at<"$[1]">(row.encoded, inner);
    CHECK(whole);
    CHECK(inner.b == "c");

    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, car{"a car", {1600, "petrol", true}, std::nullopt, {"red", "fast"}});
    std::uint32_t cc = 0;
    auto member = cbor::path_at<"$.motor.cc">(encoded, cc);
    CHECK(member);
    CHECK(cc == 1600);
    engine motor{};
    auto nested = cbor::path_at<"$.motor">(encoded, motor);
    CHECK(nested);
    CHECK(motor == engine{1600, "petrol", true});
}
