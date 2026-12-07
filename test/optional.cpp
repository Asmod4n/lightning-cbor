#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// A std::optional outside a struct is its item, or null where it is empty (RFC 8949, section 3.3, simple value
// 22). As a member of a struct it is a key that may be absent. The cases keep both meanings apart.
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

struct with_a_member {
    std::uint8_t always;
    std::optional<std::string> sometimes;
    bool operator==(const with_a_member &) const = default;
};
struct without_the_member {
    std::uint8_t always;
};
// The member of with_a_member under the same key, as a null: what a library writes that gives every member a key.
struct with_the_member_as_null {
    std::uint8_t always;
    std::nullptr_t sometimes;
};
struct with_a_list_of_optionals {
    std::vector<std::optional<std::int16_t>> list;
    bool operator==(const with_a_list_of_optionals &) const = default;
};
struct inner {
    std::string name;
    bool operator==(const inner &) const = default;
};
struct with_a_number {
    std::uint8_t name;
};

} // namespace

TEST_CASE("an optional outside a struct comes back, empty and with a value")
{
    CHECK(comes_back(std::optional<std::uint8_t>{}));
    CHECK(comes_back(std::optional<std::uint8_t>{7}));
    CHECK(comes_back(std::vector<std::optional<std::string>>{std::string{"a"}, std::nullopt, std::string{}}));
    CHECK(comes_back(std::array<std::optional<bool>, 3>{true, std::nullopt, false}));
    CHECK(comes_back(std::tuple<bool, std::optional<double>, std::optional<std::string>>{true, std::nullopt, "x"}));
    CHECK(comes_back(std::map<std::string, std::optional<std::int32_t>>{{"a", 1}, {"b", std::nullopt}}));
    CHECK(comes_back(cbor::tagged_item<3000, std::optional<std::uint16_t>>{std::nullopt}));
    CHECK(comes_back(cbor::tagged_item<3000, std::optional<std::uint16_t>>{515}));
}

TEST_CASE("an empty optional has the bytes of null and a full one the bytes of its value")
{
    CHECK(encoded(std::optional<std::string>{}) == encoded(nullptr));
    CHECK(encoded(std::optional<std::string>{"text"}) == encoded(std::string{"text"}));
    CHECK(encoded(std::tuple<std::optional<std::uint8_t>, std::optional<std::uint8_t>>{1, 2}) ==
          encoded(std::tuple<std::uint8_t, std::uint8_t>{1, 2}));
}

// The null of the specification, so that the form does not rest on this library alone.
TEST_CASE("the null of Appendix A of RFC 8949 is read as an empty optional")
{
    for (const example &row : examples_of_appendix_a()) {
        if (row.diagnostic != "null")
            continue;
        std::optional<std::uint8_t> read{9};
        REQUIRE(cbor::structs::decode(row.encoded, read));
        CHECK_FALSE(read.has_value());
        CHECK(encoded(read) == row.encoded);
        return;
    }
    FAIL("Appendix A has no row for null");
}

// A COSE_Sign1 of RFC 9052, section 4.2: its payload is a byte string, or nil where the payload travels apart
// from the message.
TEST_CASE("the payload of an array of four items is a byte string or null")
{
    using cose_sign1 = cbor::tagged_item<18, std::tuple<bytes, std::map<std::int64_t, bytes>, std::optional<bytes>, bytes>>;
    const std::vector<std::byte> protected_header = encoded(std::map<std::int64_t, std::int64_t>{{1, -7}});
    const std::vector<std::byte> payload(30, std::byte{0x55});
    const std::vector<std::byte> signature(64, std::byte{0x77});

    const std::vector<std::byte> detached = encoded(cose_sign1{{protected_header, {}, std::nullopt, signature}});
    cose_sign1 read;
    REQUIRE(cbor::structs::decode(detached, read));
    CHECK_FALSE(std::get<2>(read.content).has_value());
    CHECK(std::ranges::equal(std::get<3>(read.content), signature));

    const std::vector<std::byte> attached = encoded(cose_sign1{{protected_header, {}, bytes{payload}, signature}});
    REQUIRE(cbor::structs::decode(attached, read));
    REQUIRE(std::get<2>(read.content).has_value());
    CHECK(std::ranges::equal(*std::get<2>(read.content), payload));
    CHECK(attached.size() == detached.size() - encoded(nullptr).size() + encoded(payload).size());
}

// An item that is neither null nor the value is refused as the value alone is refused, at the same place.
TEST_CASE("an item of another kind is refused with the error of the value")
{
    const std::vector<std::byte> text = encoded(std::string{"text"});
    std::optional<std::uint8_t> number{9};
    const auto refused = cbor::structs::decode(text, number);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
    CHECK(refused.offset == 0);
    CHECK_FALSE(number.has_value());

    const std::vector<std::byte> list = encoded(std::tuple<bool, std::string>{true, "text"});
    std::tuple<bool, std::optional<std::uint8_t>> with_a_number;
    const auto inside = cbor::structs::decode(list, with_a_number);
    CHECK_FALSE(inside);
    CHECK(inside.ec == cbor::errc::incorrect_type);
    CHECK(inside.offset == list.size() - text.size());

    for (std::size_t kept = 0; kept < text.size(); ++kept) {
        const std::vector<std::byte> cut(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(kept));
        std::optional<std::string> read;
        const auto result = cbor::structs::decode(cut, read);
        CAPTURE(kept);
        CHECK_FALSE(result);
        CHECK(result.ec == cbor::errc::unexpected_end);
    }
}

// The member of a struct keeps its meaning: an empty one writes no key, and the struct has the bytes of the
// struct that has no such member.
TEST_CASE("an optional member of a struct that is empty writes no key")
{
    CHECK(encoded(with_a_member{5, std::nullopt}) == encoded(without_the_member{5}));
    CHECK(comes_back(with_a_member{5, std::nullopt}));
    CHECK(comes_back(with_a_member{5, "here"}));
    with_a_member read{1, "set before the call"};
    REQUIRE(cbor::structs::decode(encoded(without_the_member{5}), read));
    CHECK(read == with_a_member{5, std::nullopt});
}

// A view in an optional points into the message.
TEST_CASE("an optional view points into the message")
{
    const std::vector<std::byte> written = encoded(std::tuple<bool, std::string>{true, "a name"});
    std::tuple<bool, std::optional<std::string_view>> read;
    REQUIRE(cbor::structs::decode(written, read));
    REQUIRE(std::get<1>(read).has_value());
    CHECK(*std::get<1>(read) == "a name");
}

// The member of a struct is a key that is absent or present with its value. A null under the key is no value
// of the member, so it is refused at the place of that null.
TEST_CASE("a null under the key of an optional member is refused")
{
    const std::vector<std::byte> written = encoded(with_the_member_as_null{5, nullptr});
    with_a_member read{1, "set before the call"};
    const auto refused = cbor::structs::decode(written, read);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
}

TEST_CASE("a member that is a list of optionals comes back")
{
    CHECK(comes_back(with_a_list_of_optionals{{5, std::nullopt, -5}}));
    CHECK(comes_back(with_a_list_of_optionals{}));
}

// A map takes any item as a key, null too (RFC 8949, section 3.1, major type 5).
TEST_CASE("an optional is the key of a map")
{
    CHECK(comes_back(std::map<std::optional<std::string>, std::uint8_t>{{std::nullopt, 1}, {std::string{"a"}, 2}}));
}

// The error inside the value of an optional keeps its code and its place.
TEST_CASE("an error inside the value of an optional is reported at its place")
{
    const std::vector<std::byte> written = encoded(with_a_number{7});
    std::optional<inner> read;
    const auto refused = cbor::structs::decode(written, read);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::incorrect_type);
    CHECK(refused.offset == written.size() - encoded(std::uint8_t{7}).size());
}
