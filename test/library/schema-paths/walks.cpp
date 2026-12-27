#include "lots.hpp"

namespace
{

static_assert(walks<"$.item[*].cc", holder<engine>>(ways::schema_message(std::vector<engine>{{11, true},
                                                                                             {22, true}}),
                                                    18, std::vector<std::uint32_t>{11, 22}));

} // namespace

TEST_CASE("a wildcard and a slice of cbor::schema give each element")
{
    const lot value = a_lot();
    const bytes message = encoded_by_schema(value);
    const std::size_t cars = place_of<"$.cars", lot, std::vector<car>>(message);
    using u32 = std::vector<std::uint32_t>;
    using u16 = std::vector<std::uint16_t>;
    using u8 = std::vector<std::uint8_t>;
    CHECK(walks<"$.cars[*]", lot>(message, cars, value.cars));
    CHECK(walks<"$.cars[*].weight", lot>(message, cars, u32{1100, 2200, 3300, 4400}));
    CHECK(walks<"$.cars.*.weight", lot>(message, cars, u32{1100, 2200, 3300, 4400}));
    CHECK(walks<"$.cars[1:3].weight", lot>(message, cars, u32{2200, 3300}));
    CHECK(walks<"$.cars[::3].weight", lot>(message, cars, u32{1100, 4400}));
    CHECK(walks<"$.cars[-1:].weight", lot>(message, cars, u32{4400}));
    CHECK(walks<"$.cars[2:1].weight", lot>(message, cars, u32{}));
    CHECK(walks<"$.cars[::0].weight", lot>(message, cars, u32{}));
    CHECK(walks<"$.cars[*].make", lot>(
        message, cars, std::vector<std::string_view>{"alpha", "be", "gamma, the long one", "d"}));
    CHECK(walks<"$.cars[*].engines[*].cc", lot>(message, cars, u32{16, 17, 18, 19, 20, 21}));
    CHECK(walks<"$.cars[*].engines[1:].cc", lot>(message, cars, u32{17, 20, 21}));
    CHECK(walks<"$.cars[*].sizes[*]", lot>(message, cars, u16{1, 2, 3, 9, 7, 8}));
    // An element that holds no such item gives no call.
    CHECK(walks<"$.cars[*].seats", lot>(message, cars, u8{4, 5}));
    CHECK(walks<"$.cars[*].sizes[1]", lot>(message, cars, u16{2, 8}));
    CHECK(walks<"$.cars[*].engines[-2].cc", lot>(message, cars, u32{16, 20}));
    CHECK(walks<"$.cars[{}].sizes[*]", lot>(message, place_of<"$.cars[3].sizes", lot, u16>(message),
                                            u16{7, 8}, -1));
    CHECK(walks<"$.ids[1:]", lot>(message, place_of<"$.ids", lot, std::array<std::uint8_t, 3>>(message),
                                  u8{8, 9}));
    CHECK(walks<"$.spare[*].cc", lot>(message, place_of<"$.spare", lot, std::array<engine, 2>>(message),
                                      u32{14, 15}));
    CHECK(walks<"$.numbers[*]", lot>(message, place_of<"$.numbers", lot, decltype(lot::numbers)>(message),
                                     u32{7, 8, 9}));
    CHECK(walks<"$.names[*]", lot>(message, place_of<"$.names", lot, decltype(lot::names)>(message),
                                   std::vector<std::string_view>{"first name", "", "third"}));
    CHECK(walks<"$.list[*]", lot>(message, place_of<"$.list", lot, decltype(lot::list)>(message),
                                  std::vector<std::int16_t>{-1, 2, 300}));
    CHECK(walk<"$.cars[{}].sizes[*]", lot, std::uint16_t>(true, message, 9).ec == errc::path_not_found);

    std::string makes;
    CHECK(at_path<"$.cars[*].make", lot>(std::span{message},
                                         [&](std::string_view make) { makes.append(make); }));
    CHECK(unverified_at_path<"$.cars[*].make", lot>(std::span{message},
                                                    [&](std::string_view make) { makes.append(make); }));
    CHECK(makes == "alphabegamma, the long onedalphabegamma, the long oned");
    int calls = 0;
    const auto throws_at_the_second = [&](std::uint32_t) {
        if (++calls == 2)
            throw std::runtime_error("from the function");
    };
    CHECK_THROWS_AS((std::ignore = at_path<"$.cars[*].weight", lot>(message, throws_at_the_second)),
                    std::runtime_error);
    CHECK(calls == 2);
}

TEST_CASE("a walk of cbor::schema ends at a wrong head and at an element that goes backward")
{
    using root = holder<car>;
    const std::size_t place = ways::place_in_the_struct<std::vector<car>>;
    const std::vector<car> cars{
        {"a", {{1, true}}, {}, {}, 11}, {"b", {{2, true}, {3, true}}, {}, {}, 22}, {"c", {}, {}, {}, 33}};
    const bytes message = ways::schema_message(cars);
    const auto entry = [](std::size_t offset) { return schema_item(static_cast<std::uint32_t>(offset)); };
    const auto items = [](const std::vector<std::uint32_t> &numbers) {
        std::vector<bytes> all;
        for (const std::uint32_t number : numbers)
            all.push_back(ways::encoded(number));
        return all;
    };
    const std::size_t first = place_of<"$.item[0]", root, car>(message);
    const std::size_t third = place_of<"$.item[2]", root, car>(message);
    const std::size_t place_of_the_second_entry = place + 1 + 5 + size_of_an_entry;

    const bytes with_a_wrong_head = changed(message, third, ways::encoded(true));
    CHECK(walk<"$.item[*].weight", root, std::uint32_t>(true, with_a_wrong_head) ==
          calls_of_a_walk{errc::incorrect_type, third, items({11, 22})});
    CHECK(walk<"$.item[*].weight", root, std::uint32_t>(false, with_a_wrong_head) ==
          calls_of_a_walk{errc{}, place, items({11, 22, 33})});
    const bytes backward = changed(message, place_of_the_second_entry, entry(first - place));
    const bytes past_the_end = changed(message, place_of_the_second_entry, entry(70000));
    // The entry of a member stands behind the tag, the head and the number of the car. A member starts behind
    // the entries.
    const std::size_t place_of_an_entry_of_a_member = first + size_of_a_tag + 1 + 5;
    const bytes inside_the_fixed_part = changed(message, place_of_an_entry_of_a_member, entry(4));
    for (const bool is_checked : {true, false}) {
        CHECK(walk<"$.item[*].weight", root, std::uint32_t>(is_checked, backward) ==
              calls_of_a_walk{errc::incorrect_type, place_of_the_second_entry, items({11})});
        const calls_of_a_walk outside =
            walk<"$.item[*].weight", root, std::uint32_t>(is_checked, past_the_end);
        CHECK(outside.ec == errc::unexpected_end);
        CHECK(outside.items == items({11}));
        CHECK(walk<"$.item[*].make", root, std::string_view>(is_checked, inside_the_fixed_part) ==
              calls_of_a_walk{errc::incorrect_type, place_of_an_entry_of_a_member, {}});
        // The greatest count of elements.
        const std::uint32_t greatest = std::numeric_limits<std::uint32_t>::max();
        CHECK_FALSE(walk<"$.item[*].weight", root, std::uint32_t>(
                        is_checked, changed(message, place + 1, entry(greatest)))
                        .ec == errc{});
        CHECK_FALSE(walk<"$.item[-1:].sizes[*]", root, std::uint16_t>(
                        is_checked, changed(message, place + 1, entry(greatest)))
                        .ec == errc{});
    }
    // The engines of the first car stand in the second car, so the second car starts before the end of that
    // read.
    const std::size_t engines_of_the_first =
        place_of<"$.item[0].engines", root, std::vector<engine>>(message);
    const std::size_t engines_of_the_second =
        place_of<"$.item[1].engines", root, std::vector<engine>>(message);
    const std::size_t place_of_the_entry = place_of_an_entry_of_a_member + size_of_an_entry;
    REQUIRE(changed(message, place_of_the_entry, entry(engines_of_the_first - first)) == message);
    const calls_of_a_walk r = walk<"$.item[*].engines[*].cc", root, std::uint32_t>(
        true, changed(message, place_of_the_entry, entry(engines_of_the_second - first)));
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.items == items({2, 3}));
}
