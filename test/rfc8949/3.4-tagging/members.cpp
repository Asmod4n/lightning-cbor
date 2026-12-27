#include "structs.hpp"

TEST_CASE("an entry gives a member its tag, outside the tag of its type, or takes the tag of its type away")
{
    using number = tagged_item<std::uint32_t, 3732>;
    using note = tagged_item<std::string, 3734>;
    const auto by_hand = []<class Id, class Note>(const Id &id, const Note &a_note) {
        return message_by_hand<Id, Note>{id, {{{{"text", "inner"}}}}, a_note, {{"text", "bare"}}, 2, "plain"};
    };
    const message value{7, {"inner"}, "note", {"bare"}, colour::green, "plain"};
    message without = value;
    without.note.reset();
    CHECK(every_way_of_structs(value) == encoded(by_hand(number{7}, note{"note"})));
    auto same_without = by_hand(number{7}, note{});
    same_without.note.reset();
    CHECK(every_way_of_structs(without, value) == encoded(same_without));
    structs_read(encoded(by_hand(number{7}, std::string{"note"})), value);
    // The tag of `id` must come. Its item stands behind the tag, the head and the key "id", which is the
    // shortest key.
    structs_refuse<message>(encoded(by_hand(std::uint32_t{7}, note{"note"})), errc::incorrect_type,
                            size_of_a_tag + 1 + 3);
    // Structs of the least size pass the check of a count.
    every_way_of_structs(std::vector<small>(1000));
}
