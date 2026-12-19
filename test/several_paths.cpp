#include <cbor/path.hpp>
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
    return cbor::structs::at_path<"$.text", "$.user.screen_name", "$.user.followers", "$.tags[1]", "$.mentions[1].name",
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
    cbor::decode_result one = first = cbor::structs::at_path<"$.text">(bytes, to.text);
    if (one)
        one = cbor::structs::at_path<"$.user.screen_name">(bytes, to.screen_name);
    if (one)
        one = cbor::structs::at_path<"$.user.followers">(bytes, to.followers);
    if (one)
        one = cbor::structs::at_path<"$.tags[1]">(bytes, to.second_tag);
    if (one)
        one = cbor::structs::at_path<"$.mentions[1].name">(bytes, to.second_mention);
    if (one)
        one = cbor::structs::at_path<"$.user.counts.b">(bytes, to.count);
    if (one)
        one = cbor::structs::at_path<"$.by_number[1]">(bytes, to.by_one);
    if (one)
        one = cbor::structs::at_path<"$.by_number[-3]">(bytes, to.by_minus_three);
    if (one)
        one = cbor::structs::at_path<"$.place.name">(bytes, to.place);
    if (one)
        one = cbor::structs::at_path<"$.tags[9]">(bytes, to.tenth_tag);
    if (one)
        one = cbor::structs::at_path<"$.mentions[-1].name">(bytes, to.last_tag);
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
    const auto result = cbor::structs::at_path<"$.text", "$.user.nothing">(bytes, text, nothing);
    std::string alone;
    const auto single = cbor::structs::at_path<"$.user.nothing">(bytes, alone);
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
    const auto single = cbor::structs::at_path<"$.user.nothing">(bytes, alone);
    CHECK(single);
    CHECK_FALSE(alone.has_value());
    std::optional<std::string> first{"set before the call"};
    std::string text;
    const auto several = cbor::structs::at_path<"$.user.nothing", "$.text">(bytes, first, text);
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
    const auto result = cbor::structs::at_path<"$.text", "$.id.name">(bytes, text, under_a_number);
    std::optional<std::string> alone;
    const auto single = cbor::structs::at_path<"$.id.name">(bytes, alone);
    CHECK_FALSE(result);
    CHECK(result.ec == single.ec);
    CHECK(result.ec == cbor::errc::incorrect_type);
    CHECK(result.offset == single.offset);
    CHECK(text.empty());
    // A name under an array is "not there" for the one path form, and so for several.
    std::optional<std::string> under_an_array{"set before the call"};
    const auto absent = cbor::structs::at_path<"$.text", "$.tags.name">(bytes, text, under_an_array);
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
    const auto of_the_id = cbor::structs::at_path<"$.id">(bytes, id);
    const auto of_the_text = cbor::structs::at_path<"$.text">(bytes, text);
    REQUIRE(of_the_id);
    REQUIRE(of_the_text);
    const std::size_t end_of_the_id = of_the_id.offset + encoded(a_tweet().id).size();
    const std::size_t end_of_the_text = of_the_text.offset + encoded(a_tweet().text).size();
    bytes.resize(std::max(end_of_the_id, end_of_the_text));
    text.clear();
    id = 0;
    const auto cut = cbor::structs::at_path<"$.text", "$.id">(bytes, text, id);
    CHECK(cut);
    CHECK(text == a_tweet().text);
    CHECK(id == a_tweet().id);
    // One key more is asked for, and it stood behind the cut: the message ends before it.
    std::string created_at;
    const auto more = cbor::structs::at_path<"$.text", "$.id", "$.created_at">(bytes, text, id, created_at);
    CHECK_FALSE(more);
    CHECK(more.ec == cbor::errc::unexpected_end);
}

// The declaration says that bytes after the last item that a path names are not read. Here the last item is an
// element inside an array, and the bytes end behind it, before the last element of the array.
TEST_CASE("bytes behind the last element that several paths name in an array are not read")
{
    std::vector<std::byte> bytes = encoded(a_tweet());
    std::string second;
    const auto of_the_second = cbor::structs::at_path<"$.tags[1]">(bytes, second);
    REQUIRE(of_the_second);
    std::string first;
    const auto of_the_first = cbor::structs::at_path<"$.tags[0]">(bytes, first);
    REQUIRE(of_the_first);
    bytes.resize(of_the_second.offset + encoded(second).size());
    first.clear();
    second.clear();
    const auto cut = cbor::structs::at_path<"$.tags[0]", "$.tags[1]">(bytes, first, second);
    REQUIRE(cut);
    CHECK(cut.offset == of_the_first.offset);
    CHECK(first == "x");
    CHECK(second == "yy");
}

TEST_CASE("the values of several paths point into the message where they are views")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string_view text;
    std::uint32_t followers = 0;
    std::optional<std::string_view> name;
    REQUIRE(cbor::structs::at_path<"$.text", "$.user.followers", "$.user.name">(bytes, text, followers, name));
    CHECK(text == "a short text");
    CHECK(followers == 262);
    REQUIRE(name.has_value());
    CHECK(*name == "AYUMI");
    // The same read from a view of the bytes.
    std::string_view again;
    std::uint64_t id = 0;
    REQUIRE(cbor::structs::at_path<"$.id", "$.text">(std::span<const std::byte>{bytes}, id, again));
    CHECK(again == text);
}

// The paths are compared by what they select and not by how they are written.
TEST_CASE("a name in brackets and a name after a dot select the same key")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string by_dots;
    std::string by_brackets;
    REQUIRE(cbor::structs::at_path<"$.user.name", "$['user']['screen_name']">(bytes, by_dots, by_brackets));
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
        const auto result = cbor::structs::at_path<"$.b", "$.a", "$.c">(out, b, a, c);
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
    REQUIRE(cbor::structs::at_path<"$.tags[2]", "$.tags[-1]">(bytes, from_the_start, from_the_end));
    CHECK(from_the_start == "zzz");
    CHECK(from_the_end == "zzz");
}

// The forms of at_path that take one path stand beside the form with several.
TEST_CASE("the forms with one path still take their calls")
{
    const std::vector<std::byte> bytes = encoded(a_tweet());
    std::string tag;
    REQUIRE(cbor::structs::at_path<"$.tags[{}]">(bytes, tag, 2));
    CHECK(tag == "zzz");
    std::size_t count = 0;
    REQUIRE(cbor::structs::at_path<"$.tags[*]">(bytes, [&](const std::string &) { ++count; }));
    CHECK(count == 3);
    std::string last;
    REQUIRE(cbor::structs::at_path<"$.tags[-1]">(bytes, last));
    CHECK(last == "zzz");
}

// The form with a wildcard: the first path selects items, and a function object gets, for each selected item,
// the items that the further paths name inside it.
namespace
{

struct author {
    std::string name;
    std::string screen_name;
    std::uint32_t followers;
};
struct post {
    std::string created_at;
    std::string text;
    author user;
    std::optional<std::string> lang;
    std::uint32_t likes;
};
struct feed {
    std::vector<post> statuses;
    std::uint32_t count;
};

// The second and the fourth post have no language, so their maps hold no key for it.
feed a_feed()
{
    return {{{"Mon", "first", {"Ann", "ann", 1}, "en", 10},
             {"Tue", "second", {"Bob", "bob", 2}, std::nullopt, 20},
             {"Wed", "third", {"Cy", "cy", 3}, "ja", 30},
             {"Thu", "fourth", {"Di", "di", 4}, std::nullopt, 40}},
            4};
}

// What a call gets for one post.
struct seen {
    std::string text;
    std::string screen_name;
    std::optional<std::string> lang;
    std::uint32_t likes = 0;
    bool operator==(const seen &) const = default;
};

std::vector<seen> what_the_posts_hold(const feed &of)
{
    std::vector<seen> all;
    for (const post &one : of.statuses)
        all.push_back({one.text, one.user.screen_name, one.lang, one.likes});
    return all;
}

} // namespace

TEST_CASE("a function gets the fields of every selected item")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    std::vector<seen> calls;
    const auto result = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.screen_name", "$.lang", "$.likes">(
        bytes, [&](const std::string &text, std::string_view screen_name, const std::optional<std::string> &lang, std::uint32_t likes) {
            calls.push_back({text, std::string{screen_name}, lang, likes});
        });
    REQUIRE(result);
    CHECK(calls == what_the_posts_hold(a_feed()));
    // The place of the result is the place of the array, as with one path and a wildcard.
    std::size_t count = 0;
    const auto with_one_path = cbor::structs::at_path<"$.statuses[*].text">(bytes, [&](const std::string &) { ++count; });
    REQUIRE(with_one_path);
    CHECK(result.offset == with_one_path.offset);
}

// The second post has no language. A parameter that is no std::optional needs it, so the call ends there with
// the error that the path into that post gives alone, after the call for the first post.
TEST_CASE("a selected item that lacks a field ends the call with path_not_found")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    std::vector<std::string> calls;
    const auto result = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.lang">(
        bytes, [&](const std::string &text, const std::string &) { calls.push_back(text); });
    std::string alone;
    const auto single = cbor::structs::at_path<"$.statuses[1].lang">(bytes, alone);
    CHECK_FALSE(result);
    CHECK(result.ec == cbor::errc::path_not_found);
    CHECK(result.ec == single.ec);
    CHECK(result.offset == single.offset);
    CHECK(calls == std::vector<std::string>{"first"});
}

TEST_CASE("an item of another kind in a selected item ends the call at its place")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    std::size_t calls = 0;
    const auto result = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.likes">(
        bytes, [&](const std::string &, const std::string &) { ++calls; });
    std::string alone;
    const auto single = cbor::structs::at_path<"$.statuses[0].likes">(bytes, alone);
    CHECK_FALSE(result);
    CHECK(result.ec == cbor::errc::incorrect_type);
    CHECK(result.offset == single.offset);
    CHECK(calls == 0);
}

TEST_CASE("a slice and an index from an argument select the items whose fields are read")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    std::vector<std::string> calls;
    REQUIRE(cbor::structs::at_path<"$.statuses[1:3]", "$.text", "$.likes">(
        bytes, [&](const std::string &text, std::uint32_t) { calls.push_back(text); }));
    CHECK(calls == std::vector<std::string>{"second", "third"});

    const std::vector<std::byte> two_feeds = encoded(std::vector<feed>{feed{{}, 0}, a_feed()});
    calls.clear();
    REQUIRE(cbor::structs::at_path<"$[{}].statuses[*]", "$.text", "$.likes">(
        two_feeds, [&](const std::string &text, std::uint32_t) { calls.push_back(text); }, 1));
    CHECK(calls == std::vector<std::string>{"first", "second", "third", "fourth"});
}

// For every changed bit and every cut: what the calls got is what the path into that post gives alone, and no
// call is made behind an error. A cut copy has exactly its bytes.
TEST_CASE("the fields of each call are the ones that the single paths give, for every changed bit and every cut")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    constexpr unsigned bits_of_a_byte = 8;
    for (std::size_t at = 0; at < bytes.size(); ++at) {
        for (unsigned bit = 0; bit <= bits_of_a_byte; ++bit) {
            std::vector<std::byte> changed = bytes;
            if (bit < bits_of_a_byte)
                changed[at] ^= std::byte{static_cast<unsigned char>(1U << bit)};
            else
                changed.resize(at);
            std::vector<seen> calls;
            const auto result = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.screen_name", "$.lang", "$.likes">(
                changed, [&](const std::string &text, const std::string &screen_name, const std::optional<std::string> &lang,
                             std::uint32_t likes) { calls.push_back({text, screen_name, lang, likes}); });
            CAPTURE(at);
            CAPTURE(bit);
            if (bit == bits_of_a_byte)
                CHECK_FALSE(result);
            for (std::size_t i = 0; i < calls.size(); ++i) {
                seen alone;
                const auto text = cbor::structs::at_path<"$.statuses[{}].text">(changed, alone.text, i);
                const auto name = cbor::structs::at_path<"$.statuses[{}].user.screen_name">(changed, alone.screen_name, i);
                const auto lang = cbor::structs::at_path<"$.statuses[{}].lang">(changed, alone.lang, i);
                const auto likes = cbor::structs::at_path<"$.statuses[{}].likes">(changed, alone.likes, i);
                CAPTURE(i);
                // A path alone walks only to its item; the call for a post also needs the bytes of the whole
                // post, so each single read of a post that got its call succeeds.
                REQUIRE(text);
                REQUIRE(name);
                REQUIRE(lang);
                REQUIRE(likes);
                CHECK(calls[i] == alone);
            }
        }
    }
}

TEST_CASE("the parameters of the function point into the message where they are views")
{
    const std::vector<std::byte> bytes = encoded(a_feed());
    std::string all;
    REQUIRE(cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.name">(
        bytes, [&](std::string_view text, std::string_view name) { all.append(text).append(name); }));
    CHECK(all == "firstAnnsecondBobthirdCyfourthDi");
    // The same calls from a view of the bytes: each parameter points into the bytes that the view points at.
    const std::span<const std::byte> view{bytes};
    const auto points_into_the_bytes = [&](std::string_view text) {
        return static_cast<const void *>(text.data()) > static_cast<const void *>(view.data()) &&
               static_cast<const void *>(text.data()) <= static_cast<const void *>(&view.back());
    };
    std::string again;
    bool each_points_into_the_bytes = true;
    const auto from_the_view = cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.name">(
        view, [&](std::string_view text, std::string_view name) {
            again.append(text).append(name);
            each_points_into_the_bytes = each_points_into_the_bytes && points_into_the_bytes(text) && points_into_the_bytes(name);
        });
    REQUIRE(from_the_view);
    CHECK(again == all);
    CHECK(each_points_into_the_bytes);
}

namespace
{

// A document with a deep item between the fields that are read, a key that is no text and no integer, and an
// inner map behind a tag.
struct deep {
    std::vector<std::vector<std::vector<std::map<std::string, std::vector<std::uint16_t>>>>> levels;
};
struct inner_of_a_tagged {
    std::string name;
};
struct with_a_deep_item {
    std::string first;
    deep between;
    inner_of_a_tagged tagged;
    std::string last;
};

}
CBOR_DEFINE_TYPE(inner_of_a_tagged, 2201);
namespace
{

with_a_deep_item a_document_with_a_deep_item()
{
    return {"first", {{{{{{"a", {1, 2, 3}}, {"b", {}}}}, {}}, {{{{"c", {65535}}}}}}}, {"inside the tag"}, "last"};
}

} // namespace

// The pass skips the deep item between two fields and enters the map behind the tag, as one path does.
TEST_CASE("several paths pass a deep item and enter an item behind a tag")
{
    const std::vector<std::byte> bytes = encoded(a_document_with_a_deep_item());
    std::string first;
    std::string last;
    std::string inside;
    const auto result = cbor::structs::at_path<"$.last", "$.tagged.name", "$.first">(bytes, last, inside, first);
    REQUIRE(result);
    CHECK(first == "first");
    CHECK(last == "last");
    CHECK(inside == "inside the tag");
    std::string alone;
    REQUIRE(cbor::structs::at_path<"$.tagged.name">(bytes, alone));
    CHECK(alone == inside);
}

// A key that is an array, and a key that is a text of digits beside the integer of those digits: the pass takes
// the key that the path names and passes the others.
TEST_CASE("several paths tell a text key from an integer key and pass a key that is an array")
{
    using key = std::tuple<std::uint8_t, std::uint8_t>;
    const std::vector<std::byte> with_array_keys = encoded(std::map<key, std::string>{{{1, 2}, "under an array"}});
    std::optional<std::string> by_name{"set before the call"};
    std::optional<std::string> by_index{"set before the call"};
    REQUIRE(cbor::structs::at_path<"$.a", "$[1]">(with_array_keys, by_name, by_index));
    CHECK_FALSE(by_name.has_value());
    CHECK_FALSE(by_index.has_value());

    struct by_text {
        std::map<std::string, std::string> texts;
        std::map<std::int32_t, std::string> numbers;
    };
    const std::vector<std::byte> bytes = encoded(by_text{{{"1", "the text one"}}, {{1, "the integer one"}, {-1, "minus one"}}});
    std::string under_the_text;
    std::string under_the_integer;
    std::string under_minus_one;
    std::optional<std::string> integer_in_the_texts{"set before the call"};
    REQUIRE(cbor::structs::at_path<"$.texts['1']", "$.numbers[1]", "$.numbers[-1]", "$.texts[1]">(bytes, under_the_text, under_the_integer,
                                                                                    under_minus_one, integer_in_the_texts));
    CHECK(under_the_text == "the text one");
    CHECK(under_the_integer == "the integer one");
    CHECK(under_minus_one == "minus one");
    CHECK_FALSE(integer_in_the_texts.has_value());
}

TEST_CASE("several paths into an empty map and an empty array")
{
    struct empties {
        std::map<std::string, std::string> names;
        std::vector<std::string> list;
    };
    const std::vector<std::byte> bytes = encoded(empties{});
    std::optional<std::string> name{"set before the call"};
    std::optional<std::string> element{"set before the call"};
    REQUIRE(cbor::structs::at_path<"$.names.a", "$.list[0]">(bytes, name, element));
    CHECK_FALSE(name.has_value());
    CHECK_FALSE(element.has_value());
    std::string required;
    const auto refused = cbor::structs::at_path<"$.names.a", "$.list[0]">(bytes, name, required);
    CHECK_FALSE(refused);
    CHECK(refused.ec == cbor::errc::path_not_found);
}

// A call with sixteen paths, so that the count of paths that a user may give is no small number that the
// library was only tried with.
TEST_CASE("sixteen paths in one call")
{
    std::map<std::string, std::uint32_t> written;
    for (std::uint32_t i = 0; i < 16; ++i)
        written.emplace(std::string(1, static_cast<char>('a' + i)), i * 3);
    const std::vector<std::byte> bytes = encoded(written);
    std::array<std::uint32_t, 16> read{};
    REQUIRE(cbor::structs::at_path<"$.a", "$.b", "$.c", "$.d", "$.e", "$.f", "$.g", "$.h", "$.i", "$.j", "$.k", "$.l", "$.m", "$.n", "$.o", "$.p">(
        bytes, read[0], read[1], read[2], read[3], read[4], read[5], read[6], read[7], read[8], read[9], read[10], read[11], read[12],
        read[13], read[14], read[15]));
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(read[i] == i * 3);
}

// The function gets the fields of each selected item also where a deep item stands between them.
TEST_CASE("the fields of each selected item are read past a deep item")
{
    const std::vector<std::byte> bytes =
        encoded(std::vector<with_a_deep_item>{a_document_with_a_deep_item(), a_document_with_a_deep_item()});
    std::string all;
    REQUIRE(cbor::structs::at_path<"$[*]", "$.first", "$.last", "$.tagged.name">(
        bytes, [&](const std::string &first, const std::string &last, const std::string &inside) {
            all.append(first).append(last).append(inside);
        }));
    CHECK(all == "firstlastinside the tagfirstlastinside the tag");
}
