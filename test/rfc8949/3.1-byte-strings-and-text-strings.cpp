// Texts, byte strings and characters. A row is a value and its bytes, or an item and the error of the type
// that cannot hold it.
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;

// The compiler runs every way on the two sides of the first head with a byte behind it.
static_assert(holds_at_compile_time(std::string{"twenty-three characters"}));
static_assert(holds_at_compile_time(std::string{"twenty-four characters.."}));
static_assert(holds_at_compile_time(bytes{std::byte{1}, std::byte{255}}));
static_assert(holds_at_compile_time(std::array<std::byte, 24>{std::byte{1}}));

constexpr std::string_view a_long_text = "a text that is longer than a small string holds";

template <std::size_t N> void a_byte_string_of(std::size_t size_of_the_head)
{
    std::array<std::byte, N> fixed{};
    std::ranges::generate(fixed, [next = 0]() mutable { return static_cast<std::byte>(++next); });
    const bytes grown(fixed.begin(), fixed.end());
    const bytes item = every_way_of_structs(fixed);
    CHECK(item.size() == size_of_the_head + N);
    // clang does not compile a struct of cbor::schema that holds a std::array of 16 kB or more.
    if constexpr (N <= 256)
        every_way(fixed);
    CHECK(every_way_but_replace(grown, {std::byte{7}}) == item);
    CHECK(every_way_but_replace(std::span<const std::byte>{grown}) == item);
    const std::string text(N, 'x');
    CHECK(every_way_but_replace(text, "before").size() == item.size());
    CHECK(every_way_but_replace(std::string_view{text}) == encoded(text));
    // A small item stands on each side of the long one, so the encoder must keep their order.
    CHECK(encoded(std::tuple<std::uint8_t, std::string, std::uint8_t>{1, text, 3}) ==
          ways::between_two_numbers(encoded(text)));
}

} // namespace

// RFC 8949, section 3: the length takes 0, 1, 2 or 4 bytes behind the initial byte.
TEST_CASE("a text and a byte string of each size of the head")
{
    a_byte_string_of<0>(1);
    a_byte_string_of<1>(1);
    a_byte_string_of<23>(1);
    a_byte_string_of<24>(2);
    a_byte_string_of<255>(2);
    a_byte_string_of<256>(3);
    a_byte_string_of<65535>(3);
    a_byte_string_of<65536>(5);
}

TEST_CASE("a text and a byte string that the type does not take")
{
    const std::array<std::byte, 4> four{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    const std::array<std::byte, 5> five{};
    using fixed = std::array<std::byte, 4>;
    // The type states the count, so another count is another type.
    structs_refuse<fixed>(encoded(five), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::array<std::byte, 3>{}), errc::incorrect_type, 0, four);
    structs_refuse<fixed>(encoded(std::string{"abcd"}), errc::incorrect_type, 0, four);
    // A length that claims more bytes than the input holds.
    structs_refuse<std::string>(ways::the_first(150, encoded(std::string(300, 'x'))), errc::unexpected_end,
                                150, "before");

    const std::size_t place = ways::place_in_the_struct<std::string>;
    schema_refuses<std::string>(schema_message(bytes(2)), errc::incorrect_type, place);
    schema_refuses<bytes>(schema_message(std::string{"ab"}), errc::incorrect_type, place);
    schema_refuses<fixed>(schema_message(five), errc::incorrect_type, ways::place_in_the_struct<fixed>);

    // The head of cbor::schema is longer than it must be, and each decoder takes it.
    structs_read(ways::schema_item(std::string{"text"}), std::string{"text"});
    structs_read(ways::schema_item(bytes(3)), bytes(3));
}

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
