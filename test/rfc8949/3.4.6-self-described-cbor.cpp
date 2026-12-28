#include "times.hpp"

// The declaration of decode says that it passes tag 55799 of self-described CBOR (RFC 8949, section 3.4.6) at
// the start of the input. The library keeps that number, so its head is the head of tag 55798 with one added
// to the last byte.
TEST_CASE("decode passes the tag of self-described CBOR at the start, once and more")
{
    bytes head = encoded(cbor::tagged_item<std::uint8_t, 55798>{0});
    head.pop_back();
    head.back() = static_cast<std::byte>(std::to_integer<unsigned>(head.back()) + 1);
    const std::string text = "self-described";
    bytes item = encoded(text);
    for (const std::size_t tags : {1U, 2U, 3U}) {
        CAPTURE(tags);
        item = joined(head, item);
        std::string read;
        const auto r = cbor::structs::decode(joined(item, head), read);
        CHECK(r);
        CHECK(r.offset == item.size());
        CHECK(read == text);
        cbor::owning<std::string_view> view;
        CHECK(cbor::structs::decode(bytes{item}, view));
        CHECK(*view == text);
        for (std::size_t count = 0; count < item.size(); ++count) {
            const auto cut = cbor::structs::decode(ways::the_first(count, item), read);
            CHECK(cut.ec == errc::unexpected_end);
            CHECK(cut.offset == count);
            CHECK(read.empty());
        }
        std::uint8_t of_another_type = 7;
        const auto refused = cbor::structs::decode(item, of_another_type);
        CHECK(refused.ec == errc::incorrect_type);
        CHECK(refused.offset == tags * head.size());
        CHECK(of_another_type == 0);
    }
}
