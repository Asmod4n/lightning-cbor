#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// at_path with several paths gives what at_path gives for each path and its value, in one pass over the bytes.
// So each case compares it with the calls that take one path.
namespace
{

struct account {
    std::string name;
    std::string screen_name;
    std::uint32_t followers;
    std::map<std::string, std::int32_t> counts;
};
struct mention {
    std::string name;
};
struct tweet {
    std::string created_at;
    std::uint64_t id;
    std::string text;
    account user;
    std::vector<std::string> tags;
    std::vector<mention> mentions;
    std::map<std::int32_t, std::string> by_number;
    bool truncated;
};

tweet a_tweet()
{
    return {"Sun Aug 31 00:29:15 +0000 2014",
            505874924095815700ULL,
            "a short text",
            {"AYUMI", "ayuu0123", 262, {{"a", -1}, {"b", 70000}}},
            {"x", "yy", "zzz"},
            {{"first"}, {"second"}},
            {{-3, "minus three"}, {1, "one"}},
            true};
}

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> out;
    cbor::structs::encode(out, value);
    return out;
}

// What the fields of a tweet are read into.
struct fields {
    std::string text;
    std::string screen_name;
    std::uint32_t followers = 0;
    std::string second_tag;
    std::string second_mention;
    std::int32_t count = 0;
    std::string by_one;
    std::string by_minus_three;
    std::optional<std::string> place;
    std::optional<std::string> tenth_tag;
    std::string last_tag;
    bool operator==(const fields &) const = default;
};

cbor::decode_result read_with_several_paths(const std::vector<std::byte> &bytes, fields &to)
{
    return cbor::at_path<"$.text", "$.user.screen_name", "$.user.followers", "$.tags[1]", "$.mentions[1].name",
                         "$.user.counts.b", "$.by_number[1]", "$.by_number[-3]", "$.place.name", "$.tags[9]",
                         "$.mentions[-1].name">(
        bytes, to.text, to.screen_name, to.followers, to.second_tag, to.second_mention, to.count, to.by_one, to.by_minus_three,
        to.place, to.tenth_tag, to.last_tag);
}

// The same reads one after the other, each from the first byte, with the rule of the form with several paths:
// the first error ends the reads and empties every value.
cbor::decode_result read_with_single_paths(const std::vector<std::byte> &bytes, fields &to)
{
    cbor::decode_result first{};
    cbor::decode_result one = first = cbor::at_path<"$.text">(bytes, to.text);
    if (one)
        one = cbor::at_path<"$.user.screen_name">(bytes, to.screen_name);
    if (one)
        one = cbor::at_path<"$.user.followers">(bytes, to.followers);
    if (one)
        one = cbor::at_path<"$.tags[1]">(bytes, to.second_tag);
    if (one)
        one = cbor::at_path<"$.mentions[1].name">(bytes, to.second_mention);
    if (one)
        one = cbor::at_path<"$.user.counts.b">(bytes, to.count);
    if (one)
        one = cbor::at_path<"$.by_number[1]">(bytes, to.by_one);
    if (one)
        one = cbor::at_path<"$.by_number[-3]">(bytes, to.by_minus_three);
    if (one)
        one = cbor::at_path<"$.place.name">(bytes, to.place);
    if (one)
        one = cbor::at_path<"$.tags[9]">(bytes, to.tenth_tag);
    if (one)
        one = cbor::at_path<"$.mentions[-1].name">(bytes, to.last_tag);
    if (!one) {
        to = fields{};
        return one;
    }
    return first;
}

} // namespace

TEST_CASE("several paths fill each value from its path")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    fields read;
    read.place = "set before the call";
    read.tenth_tag = "set before the call";
    const auto result = read_with_several_paths(bytes, read);
    REQUIRE(result);
    CHECK(read == fields{"a short text", "ayuu0123", 262, "yy", "second", 70000, "one", "minus three", std::nullopt, std::nullopt,
                         "second"});
    fields one_by_one;
    const auto single = read_with_single_paths(bytes, one_by_one);
    CHECK(single);
    CHECK(read == one_by_one);
    CHECK(result.offset == single.offset);
}

// A change of any bit and any cut of the message: the pass over the bytes gives what the single reads give,
// the same error at the same place or the same values. A cut copy has exactly its bytes, so a read behind them
// is a read behind the allocation.
TEST_CASE("several paths give the result of the single reads for every changed bit and every cut")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    constexpr unsigned bits_of_a_byte = 8;
    for (std::size_t at = 0; at < bytes.size(); ++at) {
        for (unsigned bit = 0; bit <= bits_of_a_byte; ++bit) {
            std::vector<std::byte> changed = bytes;
            if (bit < bits_of_a_byte)
                changed[at] ^= std::byte{static_cast<unsigned char>(1U << bit)};
            else
                changed.resize(at);
            fields several;
            fields single;
            const auto of_several = read_with_several_paths(changed, several);
            const auto of_single = read_with_single_paths(changed, single);
            CAPTURE(at);
            CAPTURE(bit);
            REQUIRE(static_cast<bool>(of_several) == static_cast<bool>(of_single));
            CHECK(of_several.ec == of_single.ec);
            CHECK(of_several.offset == of_single.offset);
            CHECK(several == single);
        }
    }
}

TEST_CASE("a path that is not there is an error for a value that is no optional")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string text = "set before the call";
    std::string nothing = "set before the call";
    const auto result = cbor::at_path<"$.text", "$.user.nothing">(bytes, text, nothing);
    std::string alone;
    const auto single = cbor::at_path<"$.user.nothing">(bytes, alone);
    CHECK_FALSE(result);
    CHECK(result.ec == cbor::errc::path_not_found);
    CHECK(result.offset == single.offset);
    // The value that was filled before the error is empty again.
    CHECK(text.empty());
    CHECK(nothing.empty());
}

// The one path form has the same rule for a std::optional, so that one function has one rule.
TEST_CASE("a path that is not there leaves a std::optional empty, with one path and with several")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::optional<std::string> alone{"set before the call"};
    const auto single = cbor::at_path<"$.user.nothing">(bytes, alone);
    CHECK(single);
    CHECK_FALSE(alone.has_value());
    std::optional<std::string> first{"set before the call"};
    std::string text;
    const auto several = cbor::at_path<"$.user.nothing", "$.text">(bytes, first, text);
    CHECK(several);
    CHECK_FALSE(first.has_value());
    CHECK(text == "a short text");
    // The item of the first path is not there, so the result names no place of it.
    CHECK(several.offset == 0);
}

// An item of another kind on the way of a path is an error also for a std::optional: the path does not say
// "not there", it says another shape than the document has.
TEST_CASE("an item of another kind on the way is an error for every value")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::optional<std::string> under_a_number{"set before the call"};
    std::string text;
    const auto result = cbor::at_path<"$.text", "$.id.name">(bytes, text, under_a_number);
    std::optional<std::string> alone;
    const auto single = cbor::at_path<"$.id.name">(bytes, alone);
    CHECK_FALSE(result);
    CHECK(result.ec == single.ec);
    CHECK(result.ec == cbor::errc::incorrect_type);
    CHECK(result.offset == single.offset);
    CHECK(text.empty());
    // A name under an array is "not there" for the one path form, and so for several.
    std::optional<std::string> under_an_array{"set before the call"};
    const auto absent = cbor::at_path<"$.text", "$.tags.name">(bytes, text, under_an_array);
    CHECK(absent);
    CHECK_FALSE(under_an_array.has_value());
}

// The pass ends when every value is filled, so bytes behind the last item are not read, as with one path. The
// message is cut just behind the later of the two items, so every key behind it is gone.
TEST_CASE("bytes behind the last item of several paths are not read")
{
    std::vector<std::byte> bytes = encoded(a_tweet());
    std::string text;
    std::uint64_t id = 0;
    const auto of_the_id = cbor::at_path<"$.id">(bytes, id);
    const auto of_the_text = cbor::at_path<"$.text">(bytes, text);
    REQUIRE(of_the_id);
    REQUIRE(of_the_text);
    const std::size_t end_of_the_id = of_the_id.offset + encoded(a_tweet().id).size();
    const std::size_t end_of_the_text = of_the_text.offset + encoded(a_tweet().text).size();
    bytes.resize(std::max(end_of_the_id, end_of_the_text));
    text.clear();
    id = 0;
    const auto cut = cbor::at_path<"$.text", "$.id">(bytes, text, id);
    CHECK(cut);
    CHECK(text == a_tweet().text);
    CHECK(id == a_tweet().id);
    // One key more is asked for, and it stood behind the cut: the message ends before it.
    std::string created_at;
    const auto more = cbor::at_path<"$.text", "$.id", "$.created_at">(bytes, text, id, created_at);
    CHECK_FALSE(more);
    CHECK(more.ec == cbor::errc::unexpected_end);
}

TEST_CASE("the values of several paths point into the message where they are views")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string_view text;
    std::uint32_t followers = 0;
    std::optional<std::string_view> name;
    REQUIRE(cbor::at_path<"$.text", "$.user.followers", "$.user.name">(bytes, text, followers, name));
    CHECK(text == "a short text");
    CHECK(followers == 262);
    REQUIRE(name.has_value());
    CHECK(*name == "AYUMI");
    // The same read from a view of the bytes.
    std::string_view again;
    std::uint64_t id = 0;
    REQUIRE(cbor::at_path<"$.id", "$.text">(std::span<const std::byte>{bytes}, id, again));
    CHECK(again == text);
}

// The paths are compared by what they select and not by how they are written.
TEST_CASE("a name in brackets and a name after a dot select the same key")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string by_dots;
    std::string by_brackets;
    REQUIRE(cbor::at_path<"$.user.name", "$['user']['screen_name']">(bytes, by_dots, by_brackets));
    CHECK(by_dots == "AYUMI");
    CHECK(by_brackets == "ayuu0123");
}

TEST_CASE("several paths are read at compile time")
{
    struct two_lists {
        std::vector<std::uint16_t> a;
        std::vector<std::uint16_t> b;
    };
    constexpr bool is_read = [] {
        std::vector<std::byte> out;
        cbor::structs::encode(out, two_lists{{1, 2}, {300}});
        std::vector<std::uint16_t> a;
        std::vector<std::uint16_t> b;
        std::optional<std::vector<std::uint16_t>> c;
        const auto result = cbor::at_path<"$.b", "$.a", "$.c">(out, b, a, c);
        return result && a.size() == 2 && b.size() == 1 && b.front() == 300 && !c.has_value();
    }();
    CHECK(is_read);
}

// An index from the end and an index from the start name one element here. Each path gets it.
TEST_CASE("two of several paths that name one element of an array both get it")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string from_the_start;
    std::string from_the_end;
    REQUIRE(cbor::at_path<"$.tags[2]", "$.tags[-1]">(bytes, from_the_start, from_the_end));
    CHECK(from_the_start == "zzz");
    CHECK(from_the_end == "zzz");
}

// The forms of at_path that take one path stand beside the form with several.
TEST_CASE("the forms with one path still take their calls")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string tag;
    REQUIRE(cbor::at_path<"$.tags[{}]">(bytes, tag, 2));
    CHECK(tag == "zzz");
    std::size_t count = 0;
    REQUIRE(cbor::at_path<"$.tags[*]">(bytes, [&](const std::string &) { ++count; }));
    CHECK(count == 3);
    std::string last;
    REQUIRE(cbor::at_path<"$.tags[-1]">(bytes, last));
    CHECK(last == "zzz");
}
