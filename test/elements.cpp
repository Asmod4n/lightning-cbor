// CBOR_DEFINE_TYPE_ELEMENTS writes a struct as an array of its members in the listed order: the items of an array
// are its elements (RFC 8949, section 3.1). COSE needs this form: COSE_Sign1 is an array of four items, sent with
// tag 18 or with no tag, and the Sig_structure is an array with no tag (RFC 9052, sections 2, 4.2 and 4.4). Every
// expectation here is the bytes of a std::tuple of the same items, which tuple_and_pair.cpp and optional.cpp
// hold against the RFC.
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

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

using bytes = std::vector<std::byte>;
using header_map = std::map<std::int64_t, bytes>;

struct cose_sign1 {
    bytes protected_header;
    header_map unprotected_header;
    std::optional<bytes> payload;
    bytes signature;
    bool operator==(const cose_sign1 &) const = default;
};
struct sig_structure {
    std::string context;
    bytes body_protected;
    bytes external_aad;
    bytes payload;
    bool operator==(const sig_structure &) const = default;
};
// The list, and not the declaration, gives the order of the elements.
struct in_another_order {
    std::uint32_t first = 0;
    std::string second;
    bool operator==(const in_another_order &) const = default;
};
// One struct as a map and one as an array, for cbor::schema, which lays out both alike.
struct as_a_map {
    std::uint32_t x = 0;
    std::int16_t y = 0;
    bool operator==(const as_a_map &) const = default;
};
struct as_an_array {
    std::uint32_t x = 0;
    std::int16_t y = 0;
    bool operator==(const as_an_array &) const = default;
};
// An array of two items with no tag, beside sig_structure, an array of four.
struct in_no_tag_with_two {
    std::uint8_t a = 0;
    std::uint8_t b = 0;
    bool operator==(const in_no_tag_with_two &) const = default;
};

}
CBOR_DEFINE_TYPE_ELEMENTS(cose_sign1, cbor::optional_tag{18}, protected_header, unprotected_header, payload, signature);
CBOR_DEFINE_TYPE_ELEMENTS(sig_structure, cbor::untagged, context, body_protected, external_aad, payload);
CBOR_DEFINE_TYPE_ELEMENTS(in_another_order, 3720, second, first);
CBOR_DEFINE_TYPE_MEMBERS(as_a_map, 3721, x, y);
CBOR_DEFINE_TYPE_ELEMENTS(as_an_array, 3721, x, y);
CBOR_DEFINE_TYPE_ELEMENTS(in_no_tag_with_two, cbor::untagged, a, b);
namespace
{

using cose_sign1_as_a_tuple = std::tuple<bytes, header_map, std::optional<bytes>, bytes>;

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    return written;
}

cose_sign1 a_message(std::optional<bytes> payload)
{
    return {encoded(std::map<std::int64_t, std::int64_t>{{1, -7}}), {{4, bytes(8, std::byte{0x31})}}, std::move(payload),
            bytes(64, std::byte{0x77})};
}

// The compiler reads the bytes and every cut of them, so no read goes outside the bytes.
template <class T> constexpr bool it_comes_back_and_every_cut_fails(const T &value)
{
    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    T decoded{};
    auto read = cbor::structs::decode(written, decoded);
    if (!read || read.offset != written.size() || !(decoded == value))
        return false;
    for (std::size_t kept = 0; kept < written.size(); ++kept) {
        T cut{};
        auto r = cbor::structs::decode(std::span{written}.first(kept), cut);
        if (r || r.ec != cbor::errc::unexpected_end)
            return false;
    }
    return true;
}

static_assert(it_comes_back_and_every_cut_fails(in_another_order{7, "seven"}));
static_assert(it_comes_back_and_every_cut_fails(sig_structure{"Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}}));

TEST_CASE("a struct with elements is the array of its members in the listed order")
{
    const cose_sign1 message = a_message(bytes(100, std::byte{0x55}));
    CHECK(encoded(message) == encoded(cbor::tagged_item<cose_sign1_as_a_tuple, 18>{
                                  {message.protected_header, message.unprotected_header, message.payload, message.signature}}));
    const sig_structure to_be_signed{"Signature1", message.protected_header, {}, *message.payload};
    CHECK(encoded(to_be_signed) ==
          encoded(std::tuple{to_be_signed.context, to_be_signed.body_protected, to_be_signed.external_aad, to_be_signed.payload}));
    CHECK(encoded(in_another_order{7, "seven"}) == encoded(cbor::tagged_item<std::tuple<std::string, std::uint32_t>, 3720>{{"seven", 7}}));
}

TEST_CASE("an empty std::optional element is null and keeps its place")
{
    const cose_sign1 detached = a_message(std::nullopt);
    CHECK(encoded(detached) == encoded(cbor::tagged_item<cose_sign1_as_a_tuple, 18>{
                                   {detached.protected_header, detached.unprotected_header, std::nullopt, detached.signature}}));
    cose_sign1 read = a_message(bytes(3, std::byte{1}));
    REQUIRE(cbor::structs::decode(encoded(detached), read));
    CHECK(read == detached);
}

TEST_CASE("COSE_Sign1 is read with tag 18 and with no tag")
{
    const cose_sign1 message = a_message(bytes(100, std::byte{0x55}));
    const cose_sign1_as_a_tuple as_a_tuple{message.protected_header, message.unprotected_header, message.payload,
                                           message.signature};
    cose_sign1 read{};
    REQUIRE(cbor::structs::decode(encoded(cbor::tagged_item<cose_sign1_as_a_tuple, 18>{as_a_tuple}), read));
    CHECK(read == message);
    read = {};
    REQUIRE(cbor::structs::decode(encoded(as_a_tuple), read));
    CHECK(read == message);
}

TEST_CASE("an array of another count or a map is not a struct with elements")
{
    in_another_order read{};
    auto r = cbor::structs::decode(encoded(cbor::tagged_item<std::tuple<std::string>, 3720>{{"seven"}}), read);
    CHECK(!r);
    r = cbor::structs::decode(encoded(cbor::tagged_item<std::tuple<std::string, std::uint32_t, bool>, 3720>{{"seven", 7, true}}),
                              read);
    CHECK(!r);
    r = cbor::structs::decode(encoded(cbor::tagged_item<std::map<std::string, std::uint32_t>, 3720>{{{"first", 7}}}), read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    // The tag is right and the content is a map: the error stands at the content, behind the tag head.
    const std::vector<std::byte> map_with_its_tag =
        encoded(cbor::tagged_item<std::map<std::string, std::uint32_t>, 3720>{{{"first", 7}}});
    CHECK(r.offset == map_with_its_tag.size() - encoded(std::map<std::string, std::uint32_t>{{"first", 7}}).size());
}

// A struct with elements and no tag starts with the head of its array. Input with no bytes has no head, and the
// error is an unexpected end at the place of the head.
TEST_CASE("a struct with elements and no tag gives an unexpected end for input with no bytes")
{
    sig_structure read{"set before the call", {}, {}, {}};
    auto of_no_bytes = cbor::structs::decode(std::span<const std::byte>{}, read);
    CHECK(of_no_bytes.ec == cbor::errc::unexpected_end);
    CHECK(of_no_bytes.offset == 0);
    CHECK(read == sig_structure{});
    const std::vector<std::byte> whole = encoded(sig_structure{"Signature1", {}, {}, {}});
    auto of_the_cut = cbor::structs::decode(std::span{whole}.first(0), read);
    CHECK(of_the_cut.ec == cbor::errc::unexpected_end);
    CHECK(of_the_cut.offset == 0);
}

TEST_CASE("cbor::structs::at_path reads an element of a struct with elements by its index")
{
    const cose_sign1 message = a_message(bytes(100, std::byte{0x55}));
    bytes signature;
    REQUIRE(cbor::structs::at_path<"$[3]">(encoded(message), signature));
    CHECK(signature == message.signature);
}

TEST_CASE("a std::variant selects a struct with elements and no tag by the head of an array")
{
    using either = std::variant<std::string, sig_structure>;
    const sig_structure to_be_signed{"Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}};
    either read{};
    REQUIRE(cbor::structs::decode(encoded(to_be_signed), read));
    CHECK(read == either{to_be_signed});
    REQUIRE(cbor::structs::decode(encoded(std::string{"text"}), read));
    CHECK(read == either{std::string{"text"}});
}

TEST_CASE("a std::variant selects a struct with elements by its tag, and with an optional tag also by its count")
{
    using tagged = std::variant<in_another_order, as_an_array, std::string>;
    tagged read{};
    REQUIRE(cbor::structs::decode(encoded(as_an_array{7, -2}), read));
    CHECK(read == tagged{as_an_array{7, -2}});
    REQUIRE(cbor::structs::decode(encoded(in_another_order{7, "seven"}), read));
    CHECK(read == tagged{in_another_order{7, "seven"}});

    // COSE_Sign1 comes with tag 18 or with no tag, so the array of four items selects it as well as the tag.
    using message_or_text = std::variant<std::string, cose_sign1>;
    const cose_sign1 message = a_message(bytes(3, std::byte{1}));
    const cose_sign1_as_a_tuple as_a_tuple{message.protected_header, message.unprotected_header, message.payload,
                                           message.signature};
    message_or_text either{};
    REQUIRE(cbor::structs::decode(encoded(message), either));
    CHECK(either == message_or_text{message});
    either = std::string{};
    REQUIRE(cbor::structs::decode(encoded(as_a_tuple), either));
    CHECK(either == message_or_text{message});
}

TEST_CASE("a std::variant selects one of two structs with elements and no tag by the count of the array")
{
    using either = std::variant<sig_structure, in_no_tag_with_two>;
    either read{};
    REQUIRE(cbor::structs::decode(encoded(in_no_tag_with_two{3, 4}), read));
    CHECK(read == either{in_no_tag_with_two{3, 4}});
    const sig_structure to_be_signed{"Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}};
    REQUIRE(cbor::structs::decode(encoded(to_be_signed), read));
    CHECK(read == either{to_be_signed});
}

TEST_CASE("cbor::schema lays out a struct with elements as a struct with members")
{
    std::vector<std::byte> of_the_map;
    cbor::schema::encode(of_the_map, as_a_map{7, -2});
    std::vector<std::byte> of_the_array;
    cbor::schema::encode(of_the_array, as_an_array{7, -2});
    CHECK(of_the_map == of_the_array);
    as_an_array read{};
    REQUIRE(cbor::schema::decode(of_the_array, read));
    CHECK(read == as_an_array{7, -2});
}

}
