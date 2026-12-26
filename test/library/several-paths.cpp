#include "paths.hpp"

namespace
{

struct author {
    std::string name;
    std::map<std::string, std::int32_t> counts;
};
struct post {
    std::string text;
    author user;
    std::optional<std::string> lang;
    std::uint32_t likes;
};
struct feed {
    std::string title;
    std::vector<post> posts;
    std::map<std::int32_t, std::string> by_number;
    std::uint64_t id;
};

bytes a_feed()
{
    return encoded(feed{"a title",
                        {{"first", {"Ann", {{"a", -1}, {"b", 70000}}}, "en", 10},
                         {"second", {"Bob", {{"a", 2}}}, std::nullopt, 20},
                         {"third", {"Cy", {{"a", 3}}}, "ja", 30}},
                        {{-3, "minus three"}, {1, "one"}},
                        505874924095815700ULL});
}

// The message with one changed bit, for each bit, and each cut of the message.
template <class Check> void for_every_changed_bit_and_every_cut(const bytes &whole, const Check &check)
{
    constexpr unsigned bits_of_a_byte = 8;
    for (std::size_t at = 0; at < whole.size(); ++at) {
        check(the_first(at, whole));
        for (unsigned bit = 0; bit < bits_of_a_byte; ++bit) {
            bytes changed = whole;
            changed[at] ^= std::byte{static_cast<unsigned char>(1U << bit)};
            check(changed);
        }
    }
}

// Several paths in one call give what one call for each path gives. The first error ends the reads and
// empties each value.
template <class... T> struct values_of {
    template <cbor::path_expression... paths> static void are_the_values_of_single_paths(const bytes &item)
    {
        std::tuple<T...> several, single;
        const auto of_several =
            std::apply([&](T &...value) { return at_path<paths...>(item, value...); }, several);
        const auto of_single = std::apply(
            [&](T &...value) {
                std::optional<cbor::decode_result> first, error;
                const auto keep = [&](const cbor::decode_result &r) {
                    if (!first)
                        first = r;
                    if (!r)
                        error = r;
                    return static_cast<bool>(r);
                };
                static_cast<void>((keep(at_path<paths>(item, value)) && ...));
                return error ? *error : *first;
            },
            single);
        if (!of_single)
            single = {};
        CHECK(of_several.ec == of_single.ec);
        CHECK(of_several.offset == of_single.offset);
        CHECK(several == single);
    }
};

// What the function of a walk gets for one post.
using fields_of_a_post = std::tuple<std::string, std::string, std::optional<std::string>, std::uint32_t>;
cbor::decode_result walk_the_posts(const bytes &item, std::vector<fields_of_a_post> &calls)
{
    return at_path<"$.posts[*]", "$.text", "$.user.name", "$.lang", "$.likes">(
        item, [&](const std::string &text, std::string_view name, const std::optional<std::string> &lang,
                  std::uint32_t likes) { calls.emplace_back(text, name, lang, likes); });
}

} // namespace

TEST_CASE("several paths in one call give what each path gives alone")
{
    const bytes item = a_feed();
    std::string title, name;
    std::int32_t count = 0;
    std::uint64_t id = 0;
    std::optional<std::string> nothing = "before", lang;
    CHECK(at_path<"$.title", "$.id", "$.posts[0].user.counts.b", "$['posts'][-1]['user']['name']",
                  "$.nothing", "$.posts[0].lang">(item, title, id, count, name, nothing, lang));
    CHECK(std::tuple{title, id, count, name, nothing, lang} ==
          std::tuple{std::string{"a title"}, 505874924095815700ULL, 70000, std::string{"Cy"},
                     std::optional<std::string>{}, std::optional<std::string>{"en"}});
    using text = std::string;
    using maybe = std::optional<std::string>;
    const auto check = [](const bytes &changed) {
        values_of<text, text, std::uint32_t, text, std::int32_t, text, text, maybe, maybe, std::uint64_t>::
            are_the_values_of_single_paths<"$.title", "$.posts[1].text", "$.posts[1].likes",
                                           "$.posts[-1].text", "$.posts[0].user.counts.b", "$.by_number[1]",
                                           "$.by_number[-3]", "$.posts[1].lang", "$.posts[9].text", "$.id">(
                changed);
    };
    check(item);
    for_every_changed_bit_and_every_cut(item, check);
    values_of<text, text>::are_the_values_of_single_paths<"$.title", "$.nothing">(item);
    values_of<text, maybe>::are_the_values_of_single_paths<"$.title", "$.id.name">(item);
    values_of<text, maybe>::are_the_values_of_single_paths<"$.title", "$.posts.name">(item);
    values_of<maybe, text>::are_the_values_of_single_paths<"$.nothing", "$.title">(item);
    // One changed bit makes the two keys equal. The path takes the first of them.
    for_every_changed_bit_and_every_cut(
        encoded(map_of_texts{{"a", "x"}, {"c", "y"}}), [](const bytes &changed) {
            values_of<maybe, maybe>::are_the_values_of_single_paths<"$.a", "$.c">(changed);
        });
    // The input ends inside a key that is passed, inside an element that is passed and behind a count.
    const bytes with_a_byte_string = encoded(std::map<bytes, std::uint8_t>{{bytes(6), std::uint8_t{1}}});
    const bytes hundred = encoded(texts(100, "x"));
    for (std::size_t size = 1; size < hundred.size(); ++size) {
        if (size < with_a_byte_string.size())
            values_of<maybe, maybe>::are_the_values_of_single_paths<"$.a", "$.b">(
                the_first(size, with_a_byte_string));
        values_of<text, text>::are_the_values_of_single_paths<"$[50]", "$[1]">(the_first(size, hundred));
        values_of<text, maybe>::are_the_values_of_single_paths<"$[1]", "$[200]">(the_first(size, hundred));
    }

    // The read ends at the end of the last item that a path names.
    const bytes three = encoded(texts{"x", "yy", "zzz"});
    values_of<text, text>::are_the_values_of_single_paths<"$[1]", "$[0]">(the_first(1 + 2 + 3, three));
    CHECK(gives<"$[2]">(three, text{"zzz"}, 6));
    static_assert([] {
        text a, b;
        return ways::is_a_success(at_path<"$[1]", "$[0]">(encoded(texts{"x", "y"}), a, b)) && a == "y" &&
               b == "x";
    }());
}

TEST_CASE("a call with many paths and a call with views")
{
    std::map<std::string, std::uint32_t> written;
    for (std::uint32_t i = 0; i < 16; ++i)
        written.emplace(std::string(1, static_cast<char>('a' + i)), i * 3);
    std::array<std::uint32_t, 16> read{};
    const bytes letters = encoded(written);
    const auto reads = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return at_path<"$.a", "$.b", "$.c", "$.d", "$.e", "$.f", "$.g", "$.h", "$.i", "$.j", "$.k", "$.l",
                       "$.m", "$.n", "$.o", "$.p">(letters, read[I]...);
    };
    REQUIRE(reads(std::make_index_sequence<16>{}));
    for (std::uint32_t i = 0; i < 16; ++i)
        CHECK(read[i] == i * 3);

    const bytes item = a_feed();
    const std::span<const std::byte> view{item};
    const auto points_into_the_item = [&](std::string_view text) {
        const auto of_the_text = std::as_bytes(std::span{text});
        return !text.empty() && std::ranges::search(view, of_the_text).data() <= of_the_text.data() &&
               std::to_address(of_the_text.end()) <= std::to_address(view.end());
    };
    std::string_view title;
    std::optional<std::string_view> text;
    REQUIRE(at_path<"$.title", "$.posts[1].text">(view, title, text));
    CHECK(points_into_the_item(title));
    REQUIRE(at_path<"$.title", "$.posts[1].text">(item, title, text));
    CHECK(title == "a title");
    CHECK(text == "second");
    CHECK(points_into_the_item(title));
    CHECK(points_into_the_item(*text));
    std::string all;
    REQUIRE(at_path<"$.posts[*]", "$.text", "$.user.name">(
        view, [&](std::string_view of_the_post, std::string_view name) {
            CHECK(points_into_the_item(of_the_post));
            CHECK(points_into_the_item(name));
            all.append(of_the_post).append(name);
        }));
    CHECK(all == "firstAnnsecondBobthirdCy");
    REQUIRE(at_path<"$.posts[*].text">(view, [&](std::string_view of_the_post) {
        CHECK(points_into_the_item(of_the_post));
        all.append(of_the_post);
    }));
    CHECK(all == "firstAnnsecondBobthirdCyfirstsecondthird");
}

// The first path selects the items, and the function gets the items that the further paths name inside each
// of them.
TEST_CASE("a walk with several paths gives the fields of each selected item")
{
    const bytes item = a_feed();
    std::vector<fields_of_a_post> calls;
    texts got;
    const auto whole = walk_the_posts(item, calls);
    CHECK(whole);
    CHECK(whole.offset == walk<"$.posts[*].text">(item, got).offset);
    CHECK(calls == std::vector<fields_of_a_post>{{"first", "Ann", "en", 10},
                                                 {"second", "Bob", std::nullopt, 20},
                                                 {"third", "Cy", "ja", 30}});

    got.clear();
    const bytes two_feeds = encoded(
        std::tuple<int, feed>{1, {"", {{"a", {}, {}, 1}, {"b", {}, {}, 2}, {"c", {}, {}, 3}}, {}, 0}});
    CHECK(at_path<"$[{}].posts[1:]", "$.text", "$.likes">(
        two_feeds,
        [&](const std::string &text, std::uint32_t likes) { got.push_back(text + std::to_string(likes)); },
        1));
    CHECK(got == texts{"b2", "c3"});

    // The second post has no language, and a number is no text.
    got.clear();
    const auto missing = at_path<"$.posts[*]", "$.text", "$.lang">(
        item, [&](const std::string &text, const std::string &) { got.push_back(text); });
    std::string alone;
    CHECK(missing.ec == errc::path_not_found);
    CHECK(missing.offset == at_path<"$.posts[1].lang">(item, alone).offset);
    CHECK(got == texts{"first"});
    const auto of_another_type = at_path<"$.posts[*]", "$.text", "$.likes">(
        item, [&](const std::string &text, const std::string &) { got.push_back(text); });
    CHECK(of_another_type.ec == errc::incorrect_type);
    CHECK(of_another_type.offset == at_path<"$.posts[0].likes">(item, alone).offset);
    CHECK(got.size() == 1);

    // The declaration says that the function gets the fields of an item that is whole, so each path alone
    // gives them too.
    for_every_changed_bit_and_every_cut(item, [](const bytes &changed) {
        std::vector<fields_of_a_post> of_the_changed;
        if (changed.size() < 100)
            CHECK_FALSE(walk_the_posts(changed, of_the_changed));
        else
            std::ignore = walk_the_posts(changed, of_the_changed);
        for (std::size_t i = 0; i < of_the_changed.size(); ++i) {
            auto [text, name, lang, likes] = fields_of_a_post{};
            CHECK(at_path<"$.posts[{}].text">(changed, text, i));
            CHECK(at_path<"$.posts[{}].user.name">(changed, name, i));
            CHECK(at_path<"$.posts[{}].lang">(changed, lang, i));
            CHECK(at_path<"$.posts[{}].likes">(changed, likes, i));
            CHECK(of_the_changed[i] == fields_of_a_post{text, name, lang, likes});
        }
    });
}
