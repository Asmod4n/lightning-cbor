#include "feeds.hpp"

namespace
{

// What the function of a walk gets for one post.
using fields_of_a_post = std::tuple<std::string, std::string, std::optional<std::string>, std::uint32_t>;
cbor::decode_result walk_the_posts(const bytes &item, std::vector<fields_of_a_post> &calls)
{
    return at_path<"$.posts[*]", "$.text", "$.user.name", "$.lang", "$.likes">(
        item, [&](const std::string &text, std::string_view name, const std::optional<std::string> &lang,
                  std::uint32_t likes) { calls.emplace_back(text, name, lang, likes); });
}

} // namespace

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
