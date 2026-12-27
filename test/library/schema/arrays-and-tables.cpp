#include "structs_of_schema.hpp"

// The message is CBOR that every reader takes: here the reader of cbor::structs reads it as the arrays that
// it is.
TEST_CASE("the message of cbor::schema is a tagged array with a table of the places")
{
    using table = std::pair<std::uint32_t, std::uint32_t>;
    using texts = std::pair<std::string, std::string>;
    using on_the_wire =
        std::tuple<int, int, std::uint32_t, std::uint32_t, std::pair<table, texts>, std::string>;
    const bytes message = schema_message(std::vector<std::string>{"a", "bc"});
    cbor::tagged_item<on_the_wire, 2001> read;
    REQUIRE(cbor::structs::decode(message, read));
    // A place counts from the first byte of the struct or of the pair that holds the table. A text has a head
    // of five bytes.
    const std::uint32_t place_of_the_item = 3 + 1 + 2 + 2 + 2 * 5;
    const std::uint32_t place_of_the_first_text = 1 + 5 + 2 * 5 + 5;
    const std::uint32_t size_of_the_texts = 6 + 7;
    CHECK(read.content == on_the_wire{1,
                                      3,
                                      place_of_the_item,
                                      place_of_the_item + place_of_the_first_text + size_of_the_texts,
                                      {{place_of_the_first_text, place_of_the_first_text + 6}, {"a", "bc"}},
                                      "text"});
}

TEST_CASE("a struct with another head, another count or a wrong table is refused")
{
    const bytes of_true = ways::encoded(true);
    const std::size_t place = ways::place_in_the_struct<two_texts>;
    const std::size_t place_of_the_array = place + size_of_a_tag;
    const std::size_t place_of_the_second_entry = place_of_the_array + 1 + size_of_an_entry;
    const bytes message = schema_message(two_texts{"xx", "y"});
    const bytes shorter = schema_message(two_texts{"x", "y"});
    schema_refuses<two_texts>(changed(message, place, of_true), errc::incorrect_type, place);
    schema_refuses<two_texts>(schema_message(one_text{"a text of some length"}), errc::incorrect_type,
                              place_of_the_array, errc::incorrect_type);
    schema_refuses<two_texts>(changed(message, place_of_the_second_entry, of_true), errc::incorrect_type,
                              place_of_the_second_entry);
    // An entry that names a place before the end of the first text. The unverified read refuses it too.
    const auto wrong_entry = std::span{shorter}.subspan(place_of_the_second_entry, size_of_an_entry);
    schema_refuses<two_texts>(
        changed(message, place_of_the_second_entry, bytes(wrong_entry.begin(), wrong_entry.end())),
        errc::incorrect_type, place_of_the_second_entry, errc::incorrect_type);
    // A path to the one member follows the wrong entry and stays inside the bytes.
    using root = decltype(ways::in_a_struct(two_texts{}));
    const bytes wrong =
        changed(message, place_of_the_second_entry, bytes(wrong_entry.begin(), wrong_entry.end()));
    std::string text = "before";
    CHECK(cbor::schema::at_path<"$.item.second", root>(wrong, text).ec == errc::incorrect_type);
    CHECK(text.empty());
    CHECK(cbor::schema::unverified_at_path<"$.item.second", root>(wrong, text).ec == errc::unexpected_end);
    CHECK(text.empty());

    schema_refuses<std::pair<int, int>>(schema_message(std::tuple<int, int, int>{1, 2, 3}),
                                        errc::incorrect_type, ways::place_in_the_struct<int>);
}
