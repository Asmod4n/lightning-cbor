#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace
{

// A struct of fixed size, one of dynamic size, one whose tag head has nine bytes, and one with a head of one byte.
struct point {
    std::int32_t x;
    std::int32_t y;
    bool operator==(const point &) const = default;
};
struct named {
    std::string name;
    std::vector<std::uint16_t> numbers;
    bool operator==(const named &) const = default;
};
struct far {
    std::uint8_t one;
    bool operator==(const far &) const = default;
};
struct near {
    bool flag;
    bool operator==(const near &) const = default;
};
using code = cbor::tagged_item<3303, std::uint32_t>;
using shape = std::variant<point, named, far, near, code>;

struct holder {
    std::uint8_t before;
    shape one;
    std::vector<shape> many;
    std::optional<shape> maybe;
    std::map<std::uint8_t, shape> by_number;
    std::uint8_t after;
    bool operator==(const holder &) const = default;
};
// A variant with an alternative that is no struct and no tagged item keeps the index of the alternative.
struct with_a_number {
    std::variant<point, std::uint32_t> either;
    bool operator==(const with_a_number &) const = default;
};
struct only_a_point {
    point either;
};
struct only_a_shape {
    shape either;
    bool operator==(const only_a_shape &) const = default;
};

struct with_two {
    std::variant<point, near> either;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes;
}

}
CBOR_DEFINE_TYPE_MEMBERS(point, 3301);
CBOR_DEFINE_TYPE_MEMBERS(named, 3302);
CBOR_DEFINE_TYPE_MEMBERS(far, std::numeric_limits<std::uint64_t>::max() - 1);
CBOR_DEFINE_TYPE_MEMBERS(near, 31);
CBOR_DEFINE_TYPE_MEMBERS(holder, 3304);
CBOR_DEFINE_TYPE_MEMBERS(with_a_number, 3305);
CBOR_DEFINE_TYPE_MEMBERS(only_a_point, 3305);
CBOR_DEFINE_TYPE_MEMBERS(only_a_shape, 3305);
CBOR_DEFINE_TYPE_MEMBERS(with_two, 3305);
namespace
{

const holder a_holder{1, named{"n", {1, 2, 3}}, {point{1, -2}, code{7}, far{9}, named{"", {}}, near{true}}, point{3, 4},
                      {{2, code{8}}, {5, named{"m", {4}}}}, 2};

// The compiler writes and reads two alternatives, in both modes. No cut of the bytes reads outside of them: each
// cut is an error. The run-time test below does the same for every alternative; the compiler follows two
// within its limit of steps.
constexpr bool a_variant_of_schema_comes_back_and_every_cut_is_an_error()
{
    for (const shape &written : {shape{near{true}}, shape{code{7}}}) {
        std::vector<std::byte> bytes;
        cbor::schema::encode(bytes, only_a_shape{written});
        only_a_shape read{};
        auto r = cbor::schema::decode(bytes, read);
        only_a_shape trusted{};
        auto u = cbor::schema::unverified_decode(bytes, trusted);
        if (!r || !(read.either == written) || !u || !(trusted.either == written))
            return false;
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            only_a_shape cut{};
            auto of_the_cut = cbor::schema::decode(std::span{bytes}.first(kept), cut);
            only_a_shape cut_and_trusted{};
            auto of_the_other = cbor::schema::unverified_decode(std::span{bytes}.first(kept), cut_and_trusted);
            if (of_the_cut || of_the_cut.ec != cbor::errc::unexpected_end || of_the_other)
                return false;
        }
    }
    return true;
}
static_assert(a_variant_of_schema_comes_back_and_every_cut_is_an_error());

}

// A std::variant whose alternatives are all structs or tagged items stands on the wire as the item of its
// alternative alone, and the tag selects the alternative at the read. So the bytes of a struct that holds such a
// variant are the bytes of a struct that holds the alternative itself.
TEST_CASE("a variant of structs in cbor::schema is the item of its alternative and comes back by its tag")
{
    const std::vector<std::byte> bytes = encoded(a_holder);
    holder read{};
    auto r = cbor::schema::decode(bytes, read);
    REQUIRE(r);
    CHECK(read == a_holder);
    holder trusted{};
    auto u = cbor::schema::unverified_decode(bytes, trusted);
    REQUIRE(u);
    CHECK(trusted == a_holder);
    // The variant is a member of dynamic size and the struct a member of fixed size, so the two holders
    // differ before the item; the item itself, which stands last in both, has the same bytes.
    const std::vector<std::byte> with_the_variant = encoded(only_a_shape{point{5, 6}});
    const std::vector<std::byte> with_the_struct = encoded(only_a_point{point{5, 6}});
    shape in_the_variant;
    point in_the_struct{};
    auto of_the_variant = cbor::schema::at_path<only_a_shape, "$.either">(with_the_variant, in_the_variant);
    auto of_the_struct = cbor::schema::at_path<only_a_point, "$.either">(with_the_struct, in_the_struct);
    REQUIRE(of_the_variant);
    REQUIRE(of_the_struct);
    CHECK(std::ranges::equal(std::span{with_the_variant}.subspan(of_the_variant.offset),
                             std::span{with_the_struct}.subspan(of_the_struct.offset)));
    // A path reads the variant as its value.
    shape one;
    auto by_path = cbor::schema::at_path<holder, "$.one">(bytes, one);
    REQUIRE(by_path);
    CHECK(one == a_holder.one);
    shape third;
    auto by_index = cbor::schema::at_path<holder, "$.many[2]">(bytes, third);
    REQUIRE(by_index);
    CHECK(third == shape{far{9}});
    std::uint8_t after = 0;
    auto behind_the_variants = cbor::schema::at_path<holder, "$.after">(bytes, after);
    REQUIRE(behind_the_variants);
    CHECK(after == 2);
}

// A variant with a number as an alternative keeps the array of two with the index, as before.
TEST_CASE("a variant with a number keeps the index of its alternative")
{
    const with_a_number written{point{5, 6}};
    const std::vector<std::byte> bytes = encoded(written);
    CHECK(bytes.size() > encoded(only_a_point{point{5, 6}}).size());
    with_a_number read{};
    auto r = cbor::schema::decode(bytes, read);
    REQUIRE(r);
    CHECK(read == written);
}

// An item that starts with the tag head of no alternative is an incorrect type at its place, in both modes,
// because the tag selects the read that runs.
TEST_CASE("a tag that no alternative has is refused at its place by both modes")
{
    const std::vector<std::byte> bytes = encoded(only_a_shape{code{7}});
    shape the_item;
    auto of_the_item = cbor::schema::at_path<only_a_shape, "$.either">(bytes, the_item);
    REQUIRE(of_the_item);
    with_two read{};
    auto r = cbor::schema::decode(bytes, read);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == of_the_item.offset);
    auto u = cbor::schema::unverified_decode(bytes, read);
    CHECK(u.ec == cbor::errc::incorrect_type);
    CHECK(u.offset == of_the_item.offset);
}

// Every alternative comes back in both modes, and every cut of its bytes is an error. The tag heads here
// have one, three and nine bytes.
TEST_CASE("each alternative of a variant of cbor::schema comes back, and every cut is an error")
{
    for (const shape &written : {shape{point{1, -2}}, shape{named{"abc", {1, 2}}}, shape{far{9}}, shape{near{true}}, shape{code{7}}}) {
        const std::vector<std::byte> bytes = encoded(only_a_shape{written});
        only_a_shape read{};
        auto r = cbor::schema::decode(bytes, read);
        REQUIRE(r);
        CHECK(read.either == written);
        only_a_shape trusted{};
        auto u = cbor::schema::unverified_decode(bytes, trusted);
        REQUIRE(u);
        CHECK(trusted.either == written);
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            only_a_shape cut{};
            auto of_the_cut = cbor::schema::decode(std::span{bytes}.first(kept), cut);
            CHECK(of_the_cut.ec == cbor::errc::unexpected_end);
            only_a_shape cut_and_trusted{};
            auto of_the_other = cbor::schema::unverified_decode(std::span{bytes}.first(kept), cut_and_trusted);
            CHECK_FALSE(of_the_other);
        }
    }
}
