// An entry (member, tag) in the list of CBOR_DEFINE_TYPE_MEMBERS or CBOR_DEFINE_TYPE_ELEMENTS gives one member a
// tag, where C++ has no declaration to carry it. A tagged data item is the tag number and then its content (RFC
// 8949, section 3.4), so every expectation here is the bytes of a twin type whose member is a cbor::tagged_item
// with the same number and content: the two forms must not differ on the wire. A number on a member whose type
// has its own tag gives two tags, the one of the member outside. cbor::untagged takes the tag of the type away.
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
#include <vector>

namespace
{

using bytes = std::vector<std::byte>;
using text_map = std::map<std::string, std::string>;

struct part {
    std::string text;
    bool operator==(const part &) const = default;
};
enum class colour : std::uint8_t { red = 1, green = 2 };

struct message {
    std::uint32_t id = 0;
    part inner;
    std::optional<std::string> note;
    part bare;
    colour shade = colour::red;
    std::string plain;
    bool operator==(const message &) const = default;
};
// The same map as message, with each tag written by hand.
struct message_on_the_wire {
    cbor::tagged_item<std::uint32_t, 3732> id;
    cbor::tagged_item<cbor::tagged_item<text_map, 3730>, 3733> inner;
    std::optional<cbor::tagged_item<std::string, 3734>> note;
    text_map bare;
    std::uint8_t shade = 0;
    std::string plain;
};
// The same map as message, with a note that has no tag: the tag of the note is optional.
struct message_with_a_note_and_no_tag {
    cbor::tagged_item<std::uint32_t, 3732> id;
    cbor::tagged_item<cbor::tagged_item<text_map, 3730>, 3733> inner;
    std::optional<std::string> note;
    text_map bare;
    std::uint8_t shade = 0;
    std::string plain;
};

struct signed_message {
    std::optional<bytes> payload;
    part header;
    bool operator==(const signed_message &) const = default;
};

// The smallest member with a tag that cbor::untagged takes away: a count of these must not be refused.
struct small {
    part empty;
    std::uint8_t zero = 0;
    bool operator==(const small &) const = default;
};

}
CBOR_DEFINE_TYPE(part, 3730);
CBOR_DEFINE_TYPE(colour, 3731);
CBOR_DEFINE_TYPE_MEMBERS(message, 3735, (id, 3732), (inner, 3733), (note, cbor::optional_tag{3734}),
                         (bare, cbor::untagged), (shade, cbor::untagged), plain);
CBOR_DEFINE_TYPE_MEMBERS(message_on_the_wire, 3735, id, inner, note, bare, shade, plain);
CBOR_DEFINE_TYPE_MEMBERS(message_with_a_note_and_no_tag, 3735, id, inner, note, bare, shade, plain);
CBOR_DEFINE_TYPE_ELEMENTS(signed_message, cbor::untagged, (payload, 3736), (header, cbor::untagged));
CBOR_DEFINE_TYPE_MEMBERS(small, cbor::untagged, (empty, cbor::untagged), (zero, 3737));
namespace
{

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    return written;
}

message a_message(std::optional<std::string> note)
{
    return {7, {"inner"}, std::move(note), {"bare"}, colour::green, "plain"};
}

message_on_the_wire the_same_message_on_the_wire(std::optional<std::string> note)
{
    std::optional<cbor::tagged_item<std::string, 3734>> tagged_note;
    if (note)
        tagged_note.emplace(*note);
    return {{7}, {{{{"text", "inner"}}}}, tagged_note, {{"text", "bare"}}, 2, "plain"};
}

TEST_CASE("an entry gives a member its tag, outside the tag of the member's type")
{
    CHECK(encoded(a_message("note")) == encoded(the_same_message_on_the_wire("note")));
}

TEST_CASE("an empty std::optional member with a tag has no key in a map")
{
    CHECK(encoded(a_message(std::nullopt)) == encoded(the_same_message_on_the_wire(std::nullopt)));
    message read = a_message("old");
    REQUIRE(cbor::structs::decode(encoded(the_same_message_on_the_wire(std::nullopt)), read));
    CHECK(read == a_message(std::nullopt));
}

TEST_CASE("a member with a tag comes back, and every cut of it fails")
{
    const std::vector<std::byte> written = encoded(a_message("note"));
    message read{};
    const cbor::decode_result whole = cbor::structs::decode(written, read);
    REQUIRE(whole);
    CHECK(whole.offset == written.size());
    CHECK(read == a_message("note"));
    for (std::size_t kept = 0; kept < written.size(); ++kept) {
        message cut{};
        const cbor::decode_result r = cbor::structs::decode(std::span{written}.first(kept), cut);
        CHECK(r.ec == cbor::errc::unexpected_end);
    }
}

TEST_CASE("an optional tag of a member is read with the tag and with no tag")
{
    message_with_a_note_and_no_tag no_tag{{7}, {{{{"text", "inner"}}}}, "note", {{"text", "bare"}}, 2, "plain"};
    message read{};
    REQUIRE(cbor::structs::decode(encoded(no_tag), read));
    CHECK(read == a_message("note"));
}

TEST_CASE("a member with no tag where its entry names one is an incorrect type behind its key")
{
    const message_on_the_wire wrong = the_same_message_on_the_wire("note");
    message read{};
    // The tag of id is required; a number with no tag is refused where the item of id stands.
    std::vector<std::byte> written = encoded(wrong);
    const std::vector<std::byte> tagged_id = encoded(wrong.id);
    const std::vector<std::byte> bare_id = encoded(wrong.id.content);
    const auto where = std::ranges::search(written, tagged_id);
    REQUIRE(!where.empty());
    const auto place = static_cast<std::size_t>(where.begin() - written.begin());
    written.erase(where.begin(), where.end());
    written.insert(written.begin() + static_cast<std::ptrdiff_t>(place), bare_id.begin(), bare_id.end());
    const cbor::decode_result r = cbor::structs::decode(written, read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == place);
}

TEST_CASE("an empty std::optional element with a tag is null with no tag, and keeps its place")
{
    const signed_message detached{std::nullopt, {"h"}};
    const text_map header{{"text", "h"}};
    CHECK(encoded(detached) == encoded(std::tuple<std::optional<cbor::tagged_item<bytes, 3736>>, text_map>{std::nullopt, header}));
    const signed_message attached{bytes(3, std::byte{9}), {"h"}};
    CHECK(encoded(attached) == encoded(std::tuple<std::optional<cbor::tagged_item<bytes, 3736>>, text_map>{
                                   cbor::tagged_item<bytes, 3736>{bytes(3, std::byte{9})}, header}));
    signed_message read{bytes(1), {}};
    REQUIRE(cbor::structs::decode(encoded(detached), read));
    CHECK(read == detached);
    REQUIRE(cbor::structs::decode(encoded(attached), read));
    CHECK(read == attached);
}

// The least size is a lower bound: a count of structs that each take exactly the least size is read whole. A
// least size that counts the tag that cbor::untagged takes away would refuse it.
TEST_CASE("structs whose members take the least size with their entries are read")
{
    const std::vector<small> all(1000);
    std::vector<small> read;
    REQUIRE(cbor::structs::decode(encoded(all), read));
    CHECK(read == all);
}

}
