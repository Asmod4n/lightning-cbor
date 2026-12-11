#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

// A std::tuple and a std::pair are arrays of items of different types (RFC 8949, section 3.1, major type 4).
// The cases write with encode and read with decode, so that both agree on the form.
namespace
{

using bytes = std::span<const std::byte>;

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> out;
    cbor::structs::encode(out, value);
    return out;
}

template <class T> bool comes_back(const T &value)
{
    const std::vector<std::byte> out = encoded(value);
    T read{};
    const auto result = cbor::structs::decode(out, read);
    return result && result.offset == out.size() && read == value;
}

std::vector<std::byte> example_of_appendix_a(std::string_view diagnostic)
{
    for (const example &row : examples_of_appendix_a())
        if (row.diagnostic == diagnostic)
            return row.encoded;
    return {};
}

using mixed = std::tuple<std::int64_t, std::string, bool, std::vector<std::byte>>;
using nested = std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::string>;

// A struct that keeps pairs and tuples in its members, as a user writes a list of fields.
struct with_fields {
    std::vector<std::pair<std::string, std::string>> fields;
    std::tuple<> nothing;
    std::pair<std::uint16_t, std::uint16_t> size;
    bool operator==(const with_fields &) const = default;
};

} // namespace

TEST_CASE("a tuple and a pair come back from their bytes")
{
    CHECK(comes_back(mixed{-5, "a text", true, {std::byte{1}, std::byte{2}}}));
    CHECK(comes_back(std::pair<std::string, double>{"weight", 1.5}));
    CHECK(comes_back(nested{7, {"inside", {false, -300}}, "after"}));
    CHECK(comes_back(std::tuple<>{}));
    CHECK(comes_back(std::vector<std::pair<std::int32_t, std::string>>{{1, "one"}, {-2, "two"}}));
    CHECK(comes_back(with_fields{{{"a", "b"}, {"c", "d"}}, {}, {640, 480}}));
    CHECK(comes_back(std::map<std::string, std::tuple<std::uint8_t, bool>>{{"x", {1, true}}, {"y", {2, false}}}));
}

// The same items as a std::vector make the same bytes: a tuple adds nothing to an array.
TEST_CASE("a tuple has the bytes of an array of its items")
{
    CHECK(encoded(std::tuple<std::string, std::string, std::string>{"a", "bc", ""}) ==
          encoded(std::vector<std::string>{"a", "bc", ""}));
    CHECK(encoded(std::pair<std::string, std::string>{"a", "bc"}) == encoded(std::vector<std::string>{"a", "bc"}));
    CHECK(encoded(std::tuple<>{}) == encoded(std::vector<std::string>{}));
}

// An example of the specification, so that the form does not rest on this library alone.
TEST_CASE("an array of Appendix A of RFC 8949 is read into a tuple")
{
    using numbers = std::tuple<std::uint8_t, std::pair<std::uint8_t, std::uint8_t>, std::pair<std::uint8_t, std::uint8_t>>;
    const std::vector<std::byte> definite = example_of_appendix_a("[1, [2, 3], [4, 5]]");
    REQUIRE(!definite.empty());
    numbers read{};
    REQUIRE(cbor::structs::decode(definite, read));
    CHECK(read == numbers{1, {2, 3}, {4, 5}});
    CHECK(encoded(read) == definite);

    // The library reads no array of indefinite length; a tuple makes no exception.
    const std::vector<std::byte> indefinite = example_of_appendix_a("[_ 1, [2, 3], [4, 5]]");
    REQUIRE(!indefinite.empty());
    numbers refused{9, {9, 9}, {9, 9}};
    CHECK_FALSE(cbor::structs::decode(indefinite, refused));
}

TEST_CASE("an array of another count is refused at its head")
{
    const std::vector<std::byte> of_four = encoded(mixed{1, "x", false, {}});
    std::tuple<std::int64_t, std::string, bool> of_three;
    const auto fewer = cbor::structs::decode(of_four, of_three);
    CHECK_FALSE(fewer);
    CHECK(fewer.ec == cbor::errc::incorrect_type);
    CHECK(fewer.offset == 0);
    std::tuple<std::int64_t, std::string, bool, std::vector<std::byte>, bool> of_five;
    const auto more = cbor::structs::decode(of_four, of_five);
    CHECK_FALSE(more);
    CHECK(more.ec == cbor::errc::incorrect_type);
    CHECK(more.offset == 0);
    std::pair<std::int64_t, std::string> of_two;
    CHECK_FALSE(cbor::structs::decode(of_four, of_two));
}

// The error of an element is the error that the element gives alone, at its place in the message.
TEST_CASE("an item of another kind is refused at its place")
{
    const std::vector<std::byte> written = encoded(nested{7, {"inside", {false, -300}}, "after"});
    // The bool of the inner tuple is read as a text.
    std::tuple<std::uint8_t, std::pair<std::string, std::tuple<std::string, std::int16_t>>, std::string> wrong_inside;
    const auto inside = cbor::structs::decode(written, wrong_inside);
    CHECK_FALSE(inside);
    CHECK(inside.ec == cbor::errc::incorrect_type);
    const std::size_t place_of_the_bool = encoded(std::uint8_t{7}).size() + encoded(std::string{"inside"}).size() + 3;
    CHECK(inside.offset == place_of_the_bool);
    // The last text is read as a number.
    std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::uint8_t> wrong_last;
    const auto last = cbor::structs::decode(written, wrong_last);
    CHECK_FALSE(last);
    CHECK(last.ec == cbor::errc::incorrect_type);
    CHECK(last.offset == written.size() - encoded(std::string{"after"}).size());
}

// No cut of a message reads behind its end, whichever element the cut lies in.
TEST_CASE("a tuple that is cut short is refused at the cut")
{
    const std::vector<std::byte> written = encoded(nested{7, {"inside", {false, -300}}, "after"});
    for (std::size_t kept = 0; kept < written.size(); ++kept) {
        // The copy has exactly `kept` bytes, so a read behind them is a read behind the allocation.
        const std::vector<std::byte> cut(written.begin(), written.begin() + static_cast<std::ptrdiff_t>(kept));
        nested read{};
        const auto result = cbor::structs::decode(cut, read);
        CAPTURE(kept);
        CHECK_FALSE(result);
        CHECK(result.ec == cbor::errc::unexpected_end);
        CHECK(result.offset == kept);
    }
}

// A view in a tuple points into the message and copies nothing.
TEST_CASE("the views of a tuple point into the message")
{
    const std::vector<std::byte> payload(40, std::byte{0x5a});
    const std::vector<std::byte> written = encoded(std::tuple<std::string, std::vector<std::byte>>{"a name", payload});
    std::tuple<std::string_view, bytes> read;
    REQUIRE(cbor::structs::decode(written, read));
    CHECK(std::get<0>(read) == "a name");
    CHECK(std::ranges::equal(std::get<1>(read), payload));
    // The byte string is the last item, so its view starts where the last bytes of the message start.
    CHECK(std::get<1>(read).data() == bytes{written}.last(payload.size()).data());
}

// A COSE_Sign1 of RFC 9052, section 4.2, with a payload that is present: the tag 18 and an array of the
// protected header, the unprotected header, the payload and the signature. The header map holds the common
// case of a label that is an integer and a value that is a byte string.
TEST_CASE("a tagged tuple holds an array of four different items")
{
    using cose_sign1 = cbor::tagged_item<std::tuple<bytes, std::map<std::int64_t, bytes>, bytes, bytes>, 18>;
    const std::vector<std::byte> protected_header = encoded(std::map<std::int64_t, std::int64_t>{{1, -7}});
    const std::vector<std::byte> key_identifier(8, std::byte{0x31});
    const std::vector<std::byte> payload(100, std::byte{0x55});
    const std::vector<std::byte> signature(64, std::byte{0x77});
    const std::vector<std::byte> written = encoded(cose_sign1{{protected_header, {{4, key_identifier}}, payload, signature}});
    cose_sign1 read;
    REQUIRE(cbor::structs::decode(written, read));
    const auto &[read_protected, read_unprotected, read_payload, read_signature] = read.content;
    CHECK(std::ranges::equal(read_protected, protected_header));
    REQUIRE(read_unprotected.size() == 1);
    CHECK(std::ranges::equal(read_unprotected.at(4), key_identifier));
    CHECK(std::ranges::equal(read_payload, payload));
    CHECK(std::ranges::equal(read_signature, signature));

    // The same array under another tag is another type.
    cbor::tagged_item<std::tuple<bytes, std::map<std::int64_t, bytes>, bytes, bytes>, 98> other;
    const auto refused = cbor::structs::decode(written, other);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
}

TEST_CASE("a path reads an element of a tuple and a tuple at its end")
{
    const std::vector<std::byte> written = encoded(nested{7, {"inside", {false, -300}}, "after"});
    std::string last;
    REQUIRE(cbor::structs::at_path<"$[2]">(written, last));
    CHECK(last == "after");
    std::tuple<bool, std::int16_t> inner;
    REQUIRE(cbor::structs::at_path<"$[1][1]">(written, inner));
    CHECK(inner == std::tuple<bool, std::int16_t>{false, -300});
    std::tuple<bool, bool> of_another_kind;
    const auto refused = cbor::structs::at_path<"$[1][1]">(written, of_another_kind);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
}

// A pair is an item like any other, so it is the key of a set and the element of a set.
TEST_CASE("a set of pairs comes back")
{
    CHECK(comes_back(std::set<std::pair<std::int32_t, std::string>>{{1, "one"}, {1, "uno"}, {2, "two"}}));
}

// The compiler writes and reads a tuple, so a constant expression can hold one.
TEST_CASE("a tuple is written and read at compile time")
{
    constexpr bool comes_back_at_compile_time = [] {
        const std::tuple<std::uint8_t, std::pair<bool, std::int16_t>> value{200, {true, -2}};
        std::vector<std::byte> out;
        cbor::structs::encode(out, value);
        std::tuple<std::uint8_t, std::pair<bool, std::int16_t>> read{};
        const auto result = cbor::structs::decode(out, read);
        return result && read == value;
    }();
    CHECK(comes_back_at_compile_time);
}
