#include "described_classes.hpp"

TEST_CASE("a described class is written and read as the aggregate with the members of its list")
{
    using namespace described;
    using map_of_one = std::map<std::string, std::uint8_t>;
    CHECK(every_way_but_replace(person{7, "Ada", 1}) ==
          encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(every_way(with_a_base{{}, 4}) == encoded(tagged_item<map_of_one, 2001>{{{"own", 4}}}));
    CHECK(encoded(partly_hidden{4, 9}) == encoded(with_a_base{{}, 4}));
    CHECK(every_way(crate<std::uint8_t>{3}) == encoded(tagged_item<map_of_one, 2001>{{{"inside", 3}}}));
    CHECK(every_way_but_replace(crate<std::string>{"s"}) ==
          encoded(tagged_item<map_of_texts, 2001>{{{"another name", "s"}}}));
    CHECK(every_way(reading{1, 2}) == encoded(reading_as_an_aggregate{2, 1}));
    CHECK(ways::encoded_by_schema(reading{1, 2}) == ways::encoded_by_schema(reading_as_an_aggregate{2, 1}));

    person a_person{1, "before", 42};
    CHECK(cbor::structs::decode(encoded(person{7, "Ada", 1}), a_person));
    CHECK(a_person.cached() == 42);
    CHECK(cbor::schema::decode(ways::encoded_by_schema(person{8, "Ada", 1}), a_person));
    CHECK(a_person.id == 8);
    CHECK(a_person.cached() == 42);
    partly_hidden read{0, 8};
    CHECK(cbor::structs::decode(encoded(partly_hidden{4, 9}), read));
    CHECK(read.own == 4);
    CHECK(read.hidden == 8);
}
