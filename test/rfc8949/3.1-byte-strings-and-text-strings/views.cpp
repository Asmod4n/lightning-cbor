#include "strings.hpp"

namespace
{

template <class B> void bytes_of_this_type_are_taken()
{
    struct record {
        std::string text;
        bool operator==(const record &) const = default;
    };
    std::vector<B> of_the_text;
    cbor::structs::encode(of_the_text, a_long_text);
    const std::vector<B> item = of_the_text;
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

    std::vector<B> of_the_struct;
    cbor::schema::encode(of_the_struct, ways::in_a_struct(copy));
    const std::vector<B> message = of_the_struct;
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

// A view of an earlier message may point to bytes that are gone, so an error leaves none behind.
TEST_CASE("a view is empty after an error")
{
    const bytes item = encoded(a_long_text);
    const bytes cut = ways::the_first(item.size() - 1, item);
    std::string_view view;
    REQUIRE(cbor::structs::decode(item, view));
    CHECK(cbor::structs::decode(cut, view).ec == errc::unexpected_end);
    CHECK(view.empty());
}
