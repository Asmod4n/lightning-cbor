#include "lots.hpp"

namespace
{

static_assert(gives_the_member<"$.turbo", engine>(encoded_by_schema(engine{1600, true}), true));

} // namespace

TEST_CASE("a path of cbor::schema reads a member of each kind and an element of each container")
{
    const lot value = a_lot();
    const bytes message = encoded_by_schema(value);
    CHECK(gives_the_member<"$.id", lot>(message, value.id));
    CHECK(gives_the_member<"$.cars[2]", lot>(message, value.cars[2]));
    CHECK(gives_the_member<"$.cars[-1].weight", lot>(message, value.cars[3].weight));
    CHECK(gives_the_member<"$.cars[0].engines[1].cc", lot>(message, std::uint32_t{17}));
    CHECK(gives_the_member<"$.cars[{}].engines[{}]", lot>(message, engine{21, false}, -1, 2U));
    CHECK(gives_the_member<"$.cars[0].make", lot>(message, std::string{"alpha"}));
    CHECK(gives_the_member<"$.cars[0].seats", lot>(message, std::uint8_t{4}));
    CHECK(gives_the_element<"$.cars[3].sizes[1]", lot>(message, std::uint16_t{8}));
    CHECK(gives_the_element<"$.ids[2]", lot>(message, std::uint8_t{9}));
    CHECK(gives_the_member<"$.spare[{}]", lot>(message, value.spare[1], 1));
    CHECK(gives_the_element<"$.numbers[1]", lot>(message, std::uint32_t{8}));
    CHECK(gives_the_element<"$.numbers[{}]", lot>(message, std::uint32_t{7}, -3));
    CHECK(gives_the_member<"$.two[1].cc", lot>(message, std::uint32_t{2}));
    CHECK(gives_the_member<"$.names[2]", lot>(message, std::string{"third"}));
    CHECK(gives_the_element<"$.list[{}]", lot>(message, std::int16_t{300}, -1));

    const auto is_outside_of_each_container = [&](auto outside) {
        CAPTURE(outside);
        CHECK(finds_nothing<"$.cars[{}].weight", lot>(message, std::uint32_t{7}, outside));
        CHECK(finds_nothing<"$.names[{}]", lot>(message, std::string{"before"}, outside));
        CHECK(finds_nothing<"$.list[{}]", lot>(message, std::int16_t{7}, outside));
        CHECK(finds_nothing<"$.numbers[{}]", lot>(message, std::uint32_t{7}, outside));
        CHECK(finds_nothing<"$.spare[{}].cc", lot>(message, std::uint32_t{7}, outside));
    };
    for (const std::int64_t outside :
         {std::int64_t{4}, std::int64_t{-5}, std::numeric_limits<std::int64_t>::max(),
          std::numeric_limits<std::int64_t>::min()})
        is_outside_of_each_container(outside);
    for (const std::uint64_t outside : {std::uint64_t{4}, std::numeric_limits<std::uint64_t>::max()})
        is_outside_of_each_container(outside);
    CHECK(finds_nothing<"$.cars[1].sizes[0]", lot>(message, std::uint16_t{7}));
    CHECK(finds_nothing<"$.cars[1].seats", lot>(message, std::uint8_t{7}));
    CHECK(finds_nothing<"$.cars[{}].weight", lot>(encoded_by_schema(lot{}), std::uint32_t{7}, -1));
}

TEST_CASE("a path refuses a wrong head on its way at the place of the head")
{
    const bytes message = encoded_by_schema(a_lot());
    const bytes of_true = ways::encoded(true);
    const std::size_t numbers = place_of<"$.numbers", lot, decltype(lot::numbers)>(message);
    const std::size_t two = place_of<"$.two", lot, decltype(lot::two)>(message);
    const std::size_t list = place_of<"$.list", lot, decltype(lot::list)>(message);
    const std::size_t names = place_of<"$.names", lot, decltype(lot::names)>(message);
    const std::size_t third_car = place_of<"$.cars[2]", lot, car>(message);
    const std::size_t place_of_the_second_name = names + 1 + 5 + size_of_an_entry;
    CHECK(fails<"$.numbers[1]", lot>(changed(message, numbers, of_true), std::uint32_t{7},
                                     errc::incorrect_type, numbers, errc{}));
    CHECK(fails<"$.two[1].cc", lot>(changed(message, two, of_true), std::uint32_t{7}, errc::incorrect_type,
                                    two, errc{}));
    CHECK(fails<"$.list[1]", lot>(changed(message, list, of_true), std::int16_t{7}, errc::incorrect_type,
                                  list, errc{}));
    CHECK(fails<"$.cars[2].weight", lot>(changed(message, third_car, of_true), std::uint32_t{7},
                                         errc::incorrect_type, third_car, errc{}));
    CHECK(fails<"$.names[1]", lot>(changed(message, place_of_the_second_name, of_true), std::string{"before"},
                                   errc::incorrect_type, place_of_the_second_name, errc{}));
    CHECK(
        fails<"$.id", lot>(changed(message, 0, of_true), std::uint16_t{7}, errc::incorrect_type, 0, errc{}));
}
