#include "strings.hpp"

namespace
{

template <class B> void bytes_of_this_type_are_taken()
{
    struct record {
        std::string text;
        bool operator==(const record &) const = default;
    };
    std::vector<B> item;
    cbor::structs::encode(item, a_long_text);
    const std::vector<B> written = item;
    std::string copy;
    REQUIRE(cbor::structs::decode(item, copy));
    CHECK(copy == a_long_text);
    // A decode moves the message, so the view points to the place where the text lay before.
    const void *const place_of_the_text = &*(item.end() - std::ssize(a_long_text));
    cbor::owning<std::string_view, std::vector<B>> text;
    REQUIRE(cbor::structs::decode(std::move(item), text));
    CHECK(*text == a_long_text);
    CHECK(static_cast<const void *>(text->data()) == place_of_the_text);
    // The message comes back as it was, and the value holds no view any more.
    item = std::move(text).base();
    CHECK(item == written);
    CHECK(text->empty());
    CHECK(static_cast<const void *>(&*(item.end() - std::ssize(a_long_text))) == place_of_the_text);

    std::vector<B> message;
    cbor::schema::encode(message, ways::in_a_struct(copy));
    using root = decltype(ways::in_a_struct(copy));
    using root_of_a_view = decltype(ways::in_a_struct(a_long_text));
    const void *const place_in_the_message =
        &message[ways::place_in_the_struct<std::string> + 1 + sizeof(std::uint32_t)];
    const auto is_in_the_message = [&](const cbor::decode_result &r, std::string_view found) {
        CHECK(r);
        CHECK(found == a_long_text);
        CHECK(static_cast<const void *>(found.data()) == place_in_the_message);
    };
    cbor::owning<root_of_a_view, std::vector<B>> whole;
    const cbor::decode_result checked = cbor::schema::decode(std::move(message), whole);
    is_in_the_message(checked, whole->item);
    const cbor::decode_result trusted = cbor::schema::unverified_decode(std::move(whole).base(), whole);
    is_in_the_message(trusted, whole->item);
    const cbor::decode_result by_path = cbor::schema::at_path<"$.item", root>(std::move(whole).base(), text);
    is_in_the_message(by_path, *text);
    const cbor::decode_result by_trusted_path =
        cbor::schema::unverified_at_path<"$.item", root>(std::move(text).base(), text);
    is_in_the_message(by_trusted_path, *text);
}

} // namespace

TEST_CASE("the input and the output are bytes of each type, and a view points into the input")
{
    bytes_of_this_type_are_taken<std::byte>();
    bytes_of_this_type_are_taken<unsigned char>();
    bytes_of_this_type_are_taken<char>();
}

// The declaration of cbor::owning says that it keeps the bytes that its views point into.
TEST_CASE("an owning keeps the bytes of its view, also after a move")
{
    using owning_text = cbor::owning<std::string_view, bytes>;
    owning_text first;
    REQUIRE(cbor::structs::decode(encoded(a_long_text), first));
    owning_text second = std::move(first);
    CHECK(*second == a_long_text);
    CHECK(first->empty());
    const std::string another = "another text that is longer than a small string holds";
    REQUIRE(cbor::structs::decode(encoded(another), first));
    second = std::move(first);
    CHECK(*second == another);
    CHECK(first->empty());
    bytes cut = encoded(another);
    cut.pop_back();
    CHECK(cbor::structs::decode(std::move(cut), second).ec == errc::unexpected_end);
    CHECK(second->empty());
}
