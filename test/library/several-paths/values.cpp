#include "feeds.hpp"

namespace
{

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
