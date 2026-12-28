#include "structs.hpp"

// The declaration of decode says that it reads the first item and gives the place behind it.
TEST_CASE("items one after another are read one by one, and a value can own its bytes")
{
    const shape first{{1, -2}, {{3, 4}}, {}, std::nullopt};
    const shape second{{5, 6}, {}, {{"a", {7, 8}}}, point{9, 9}};
    shape read;
    const auto reads = [&](const shape &expected, const cbor::decode_result &r, std::size_t size) {
        return ways::is_a_success(r) && r.offset == size && read == expected;
    };
    bytes both = encoded(first);
    const std::size_t end_of_the_first = both.size();
    cbor::structs::encode(both, second);
    CHECK(reads(first, cbor::structs::decode(both, read), end_of_the_first));
    CHECK(reads(second, cbor::structs::decode(std::span{both}.subspan(end_of_the_first), read),
                both.size() - end_of_the_first));

    bytes messages = ways::encoded_by_schema(first);
    const std::size_t end = messages.size();
    cbor::schema::encode(messages, second);
    CHECK(reads(first, cbor::schema::decode(messages, read), end));
    CHECK(reads(second, cbor::schema::decode(std::span{messages}.subspan(end), read), messages.size() - end));

    cbor::owning<shape> owner;
    CHECK(cbor::structs::decode(encoded(second), owner));
    CHECK(*owner == second);

    const bytes some_bytes(3, std::byte{9});
    const bytes with_views = encoded(views{"a view", some_bytes});
    cbor::owning<views> view;
    REQUIRE(cbor::structs::decode(bytes{with_views}, view));
    CHECK(view->text == "a view");
    CHECK(std::ranges::equal(view->bytes, some_bytes));
    CHECK(std::move(view).base() == with_views);
    CHECK((view->text.empty() && view->bytes.empty()));
}
