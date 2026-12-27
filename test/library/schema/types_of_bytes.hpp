#pragma once
#include "structs_of_schema.hpp"

namespace
{

template <class B> void the_bytes_stand_in_a_vector_of_this_type()
{
    using value_type = std::tuple<mixed, std::map<std::string, std::uint16_t>,
                                  std::variant<std::string, double>, std::vector<nested>>;
    const auto value =
        ways::in_a_struct(value_type{{"a name", 515, {{"a", "bc"}}, {}, {}, 1.5}, {{"a", 7}}, 2.5, {{}, {}}});
    std::vector<B> of_schema, of_structs;
    cbor::schema::encode(of_schema, value);
    cbor::structs::encode(of_structs, value);
    CHECK(std::ranges::equal(std::as_bytes(std::span{of_schema}), ways::encoded_by_schema(value)));
    CHECK(std::ranges::equal(std::as_bytes(std::span{of_structs}), ways::encoded(value)));
    auto read = ways::in_a_struct(value_type{});
    CHECK(cbor::schema::decode(of_schema, read));
    CHECK(read.item == value.item);
    read = {};
    CHECK(cbor::structs::decode(of_structs, read));
    CHECK(read.item == value.item);
}

} // namespace
