#include "structs.hpp"

TEST_CASE("a tuple and a pair are the array of their items")
{
    using numbers_and_text =
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::string>;
    static_assert(
        holds_at_compile_time(std::tuple<std::uint8_t, std::pair<bool, std::int16_t>>{200, {true, -2}}));
    const numbers_and_text value{7, {"inside", {false, -300}}, "after"};
    const bytes written = every_way_but_replace(value);
    CHECK(every_way(std::tuple<>{}) == encoded(std::vector<std::string>{}));
    CHECK(every_way_but_replace(std::pair<std::string, std::string>{"a", "bc"}) ==
          encoded(std::vector<std::string>{"a", "bc"}));
    every_way(std::pair<std::uint16_t, double>{640, 1.5});
    every_way_but_replace(std::vector<std::pair<std::int32_t, std::string>>{{1, "one"}, {-2, "two"}});
    every_way_but_replace(
        std::map<std::string, std::tuple<std::uint8_t, bool>>{{"x", {1, true}}, {"y", {2, false}}});
    structs_refuse<std::tuple<std::string>>(encoded(std::vector<std::string>{"a", "bc"}),
                                            errc::incorrect_type, 0, {"before"});
    structs_refuse<std::tuple<std::string, std::string, std::string>>(
        encoded(std::vector<std::string>{"a", "bc"}), errc::incorrect_type, 0);
    // The bool stands behind the heads of the arrays, the number 7 and the text "inside".
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<std::string, std::int16_t>>, std::string>>(
        written, errc::incorrect_type, 1 + 1 + 1 + 7 + 1);
    structs_refuse<
        std::tuple<std::uint8_t, std::pair<std::string, std::tuple<bool, std::int16_t>>, std::uint8_t>>(
        written, errc::incorrect_type, written.size() - encoded(std::string{"after"}).size());
}

TEST_CASE("a struct with elements is the array of its members in the listed order")
{
    using as_a_tuple = std::tuple<bytes, std::map<std::int64_t, bytes>, std::optional<bytes>, bytes>;
    const cose_sign1 attached{
        bytes(3, std::byte{1}), {{4, bytes(8, std::byte{0x31})}}, bytes(100, std::byte{0x55}), bytes(64)};
    cose_sign1 detached = attached;
    detached.payload.reset();
    for (const cose_sign1 &value : {attached, detached}) {
        const as_a_tuple same{value.protected_header, value.unprotected_header, value.payload,
                              value.signature};
        CHECK(every_way_but_replace(value, attached) == encoded(tagged_item<as_a_tuple, 18>{same}));
        structs_read(encoded(same), value);
    }
    const sig_structure to_be_signed{"Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}};
    CHECK(every_way_of_structs(to_be_signed, {"before", {}, {}, {}}) ==
          encoded(std::tuple<std::string, bytes, bytes, bytes>{
              "Signature1", {std::byte{0xa0}}, {}, {std::byte{1}}}));

    CHECK(every_way_but_replace(in_another_order{7, "seven"}) ==
          encoded(tagged_item<std::tuple<std::string, std::uint32_t>, 3720>{{"seven", 7}}));
    structs_refuse<in_another_order>(encoded(tagged_item<std::tuple<std::string>, 3720>{{"seven"}}),
                                     errc::incorrect_type, size_of_a_tag);
    structs_refuse<in_another_order>(
        encoded(tagged_item<std::tuple<std::string, int, bool>, 3720>{{"seven", 7, true}}),
        errc::incorrect_type, size_of_a_tag);
    structs_refuse<in_another_order>(encoded(tagged_item<map_of_numbers, 3720>{{{"first", 7}}}),
                                     errc::incorrect_type, size_of_a_tag);

    // An empty element is null with no tag.
    const map_of_texts header{{"text", "h"}};
    using tagged_payload = tagged_item<bytes, 3736>;
    CHECK(every_way_of_structs(signed_message{std::nullopt, {"h"}}, {bytes(1), {}}) ==
          encoded(std::tuple{nullptr, header}));
    CHECK(every_way_of_structs(signed_message{bytes(3), {"h"}}) ==
          encoded(std::tuple{tagged_payload{bytes(3)}, header}));
}
