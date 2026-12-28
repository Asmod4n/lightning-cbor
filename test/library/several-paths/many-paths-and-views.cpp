#include "feeds.hpp"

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
    cbor::owning<std::tuple<std::string_view, std::optional<std::string_view>, std::string>> parked;
    REQUIRE(at_path<"$.title", "$.posts[1].text", "$.posts[1].user.name">(bytes{item}, parked));
    CHECK(*parked == std::tuple{"a title", "second", "Bob"});
    // Each value is empty after an error, and the message comes back all the same.
    CHECK(at_path<"$.title", "$.no_post", "$.posts">(bytes{item}, parked).ec == cbor::errc::incorrect_type);
    CHECK(*parked == std::tuple{"", std::nullopt, ""});
    CHECK(std::move(parked).base() == item);
    cbor::owning<std::string_view> last_name;
    REQUIRE(at_path<"$.posts[{}].user.name">(bytes{item}, last_name, -1));
    CHECK(*last_name == "Cy");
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
