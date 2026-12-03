// In a build with no WITH_UTF8CHECKS, a std::u8string passes as a std::string does: no check, at the read and
// at the write. This file takes the macro away, so the compiler proves the round trip of a text that is not
// UTF-8 through cbor::structs and cbor::schema in such a build. clang with libstdc++ does not build a
// std::u8string in a constant expression, so for clang this file shows only that the calls compile.
#undef WITH_UTF8CHECKS
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <string>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    std::u8string name;
    constexpr bool operator==(const record &) const = default;
};

constexpr bool a_text_that_is_not_utf8_comes_back()
{
    record value{7, {}};
    value.name.push_back(static_cast<char8_t>(0x80));
    std::vector<std::byte> as_a_map, as_a_schema;
    cbor::structs::encode(as_a_map, value);
    cbor::schema::encode(as_a_schema, value);
    record from_the_map{}, from_the_schema{};
    auto a = cbor::structs::decode(as_a_map, from_the_map);
    auto b = cbor::schema::decode(as_a_schema, from_the_schema);
    return a && b && from_the_map == value && from_the_schema == value;
}
#if !defined(__clang__)
static_assert(a_text_that_is_not_utf8_comes_back());
#endif

bool use()
{
    return a_text_that_is_not_utf8_comes_back();
}
