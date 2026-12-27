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
    std::string_view view;
    std::string copy;
    REQUIRE(cbor::structs::decode(item, view));
    REQUIRE(cbor::structs::decode(item, copy));
    CHECK(view == a_long_text);
    CHECK(copy == a_long_text);
    // A view points into the input, and a copy does not.
    CHECK(static_cast<const void *>(view.data()) ==
          static_cast<const void *>(&*(item.end() - std::ssize(view))));
    CHECK(static_cast<const void *>(copy.data()) != static_cast<const void *>(view.data()));

    std::vector<B> message;
    cbor::schema::encode(message, ways::in_a_struct(copy));
    using root = decltype(ways::in_a_struct(copy));
    using root_of_a_view = decltype(ways::in_a_struct(view));
    const std::span<const B> as_a_span{message};
    const void *const place_of_the_text =
        &message[ways::place_in_the_struct<std::string> + 1 + sizeof(std::uint32_t)];
    const auto is_in_the_message = [&](const cbor::decode_result &r, std::string_view text) {
        CHECK(r);
        CHECK(text == a_long_text);
        CHECK(static_cast<const void *>(text.data()) == place_of_the_text);
    };
    root_of_a_view read{};
    is_in_the_message(cbor::schema::decode(message, read), read.item);
    is_in_the_message(cbor::schema::decode(as_a_span, read), read.item);
    is_in_the_message(cbor::schema::unverified_decode(message, read), read.item);
    is_in_the_message(cbor::schema::unverified_decode(as_a_span, read), read.item);
    is_in_the_message(cbor::schema::at_path<"$.item", root>(message, view), view);
    is_in_the_message(cbor::schema::at_path<"$.item", root>(as_a_span, view), view);
    is_in_the_message(cbor::schema::unverified_at_path<"$.item", root>(message, view), view);
    is_in_the_message(cbor::schema::unverified_at_path<"$.item", root>(as_a_span, view), view);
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
