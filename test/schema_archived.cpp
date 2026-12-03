#include "schema_types.hpp"

#include <doctest/doctest.h>

#if !defined(__clang__)
static_assert(the_struct_comes_back_and_every_cut_fails_in_both_modes(window{{640, 480}, {{1, 2}, {3, 4}}, "t", {{8}}}));
#endif

// The declaration of cbor::tag gives two ways to name the tag of a struct. Each gives the same bytes, and a
// struct that names its tag in one way reads what a struct of the same shape wrote with another way.
TEST_CASE("each way to name the tag of a struct gives the same bytes")
{
    std::vector<std::byte> from_outside, by_member;
    cbor::schema::encode(from_outside, their::size{640, 480});
    cbor::schema::encode(by_member, size_with_a_member_tag{640, 480});
    CHECK(from_outside == by_member);
    their::size back{};
    auto r = cbor::schema::decode(by_member, back);
    CHECK(r);
    CHECK(back == their::size{640, 480});
}

// A struct with a tag from outside stands inside a struct, in a vector, and beside a tagged item around a
// tagged item; a path reaches a member behind the tags.
TEST_CASE("a struct with tagged structs and a tag around a tag comes back, and a path reaches into it")
{
    const window value{{640, 480}, {{1, 2}, {3, 4}}, "title", {{8}}};
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, value);
    window checked{}, unverified{};
    auto first = cbor::schema::decode(encoded, checked);
    auto second = cbor::schema::unverified_decode(encoded, unverified);
    CHECK(first);
    CHECK(second);
    CHECK(checked == value);
    CHECK(unverified == value);
    std::uint16_t height = 0;
    auto by_path = cbor::schema::at_path<window, "$.panes[1].height">(encoded, height);
    CHECK(by_path);
    CHECK(height == 4);
}

// clang ends a constant expression after a fixed count of steps, and the tag of each struct adds steps. So
// g++ proves these three values at compile time, and clang runs them here.
#if defined(__clang__)
TEST_CASE("the values that one compiler does not prove at compile time come back, and every cut fails")
{
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(
        holds_optionals{7, "ab", point{-1, 2}, 9, {std::int16_t{-3}, std::nullopt}}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(holds_tagged_structs{{-1, 2}, {"n", 3}, {{4, -5}}, 6}));
    CHECK(the_struct_comes_back_and_every_cut_fails_in_both_modes(window{{640, 480}, {{1, 2}, {3, 4}}, "t", {{8}}}));
}
#endif

static_assert(an_archived_struct_holds_the_bytes_of_the_encode_and_gives_each_member());

// The object holds the bytes of the wire and nothing else: one tag of three bytes and one array head for each
// of the four structs, then the members: a uint16, two times a uint32 and a bool for each of three motors,
// the head of the std::array, an int64, a double and an enumeration of one byte.
static_assert(sizeof(cbor::schema::archived<car_of_fixed_size>) ==
              4 * (size_of_the_tag_head + 1) + 3 + 3 * (5 + 1) + 1 + 9 + 9 + 2);

// A path names a member that the struct has; a name that it does not have, an index outside of the
// std::array and a pair of braces do not compile.
static_assert(gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.motor.turbo"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.motor.fuel"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.spare[2]"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.spare[{}]"}>);
static_assert(!gives_the_member_at<car_of_fixed_size, cbor::path_expression{"$.id.more"}>);

// The object has a fixed size, so a struct with a text has no archived form.
static_assert(is_archived<car_of_fixed_size> && !is_archived<two_texts>);

// set takes the type of the member and no other, so no number changes its type on the way.
static_assert(is_stored_as_the_cc<std::uint32_t> && !is_stored_as_the_cc<int> && !is_stored_as_the_cc<std::uint16_t>);

// The declaration of decode into an archived object says that it checks each head, that encoded may be longer
// than the item, and that the destination holds what it held before after an error.
TEST_CASE("decode into an archived struct copies checked bytes and refuses a cut and another type")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_car);
    const std::size_t size_of_the_item = encoded.size();
    encoded.push_back(std::byte{0});
    const car_of_fixed_size before{1, {2, false}, {}, 3, 4.0, color::red};
    cbor::schema::archived<car_of_fixed_size> archived{before};
    auto r = cbor::schema::decode(encoded, archived);
    CHECK(r);
    CHECK(r.offset == size_of_the_item);
    CHECK(archived.value() == a_car);

    for (std::size_t kept = 0; kept < size_of_the_item; ++kept) {
        cbor::schema::archived<car_of_fixed_size> cut{before};
        auto failed = cbor::schema::decode(std::span{encoded}.first(kept), cut);
        CHECK_FALSE(failed);
        CHECK(failed.ec == cbor::errc::unexpected_end);
        CHECK(failed.offset == kept);
        CHECK(cut.value() == before);
    }

    // The bytes of a struct of the same size with a float where the uint32 stands.
    std::vector<std::byte> of_another_type;
    cbor::schema::encode(of_another_type, holds_a_float{1.5F, 7});
    const holds_a_uint32 kept_value{9, 9};
    cbor::schema::archived<holds_a_uint32> refused{kept_value};
    auto wrong = cbor::schema::decode(of_another_type, refused);
    holds_a_uint32 into_the_struct{};
    auto the_same_error = cbor::schema::decode(of_another_type, into_the_struct);
    CHECK_FALSE(wrong);
    CHECK(wrong.ec == the_same_error.ec);
    CHECK(wrong.offset == the_same_error.offset);
    CHECK(wrong.ec == cbor::errc::incorrect_type);
    CHECK(refused.get<"$.value">() == 9);
}

// The declaration of archived says that it throws for a date that is no date of the calendar, at the
// construction and at set, and that the object holds what it held before.
TEST_CASE("an archived struct refuses a date that is no date of the calendar")
{
    const std::chrono::year_month_day no_date = std::chrono::year{2001} / std::chrono::February / 30;
    CHECK_THROWS_AS(cbor::schema::archived<holds_a_date>{holds_a_date{no_date}}, std::invalid_argument);
    cbor::schema::archived<holds_a_date> archived{holds_a_date{a_date(2000, 1, 1)}};
    CHECK_THROWS_AS(archived.set<"$.day">(no_date), std::invalid_argument);
    CHECK(archived.get<"$.day">() == a_date(2000, 1, 1));
    archived.set<"$.day">(a_date(1969, 12, 31));
    CHECK(archived.value().day == a_date(1969, 12, 31));
}

static_assert(a_view_gives_each_member_of_checked_bytes_where_they_stand());

// A view of a temporary that owns its bytes would outlive them, so it does not compile; a named buffer and a
// std::span do. A buffer of char is no buffer of std::byte, and the view copies and casts nothing.
static_assert(is_accessed<std::vector<std::byte> &> && is_accessed<const std::vector<std::byte> &> &&
              is_accessed<std::span<const std::byte>>);
static_assert(!is_accessed<std::vector<std::byte>> && !is_accessed<std::vector<char> &>);
static_assert(!std::constructible_from<cbor::schema::archived_view<car_of_fixed_size>,
                                       cbor::schema::archived<car_of_fixed_size>>);
static_assert(!std::default_initializable<cbor::schema::archived_view<car_of_fixed_size>>);

// access gives the error that decode gives for the same bytes: the end of the bytes for each cut, and the
// place of the head for another type.
TEST_CASE("access refuses a cut and another type with the error of decode")
{
    std::vector<std::byte> encoded;
    cbor::schema::encode(encoded, a_car);
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        const auto cut = cbor::schema::access<car_of_fixed_size>(std::span{encoded}.first(kept));
        REQUIRE_FALSE(cut);
        CHECK(cut.error().ec == cbor::errc::unexpected_end);
        CHECK(cut.error().offset == kept);
    }
    std::vector<std::byte> of_another_type;
    cbor::schema::encode(of_another_type, holds_a_float{1.5F, 7});
    holds_a_uint32 into_the_struct{};
    auto the_same_error = cbor::schema::decode(of_another_type, into_the_struct);
    const auto wrong = cbor::schema::access<holds_a_uint32>(of_another_type);
    REQUIRE_FALSE(wrong);
    CHECK(wrong.error().ec == the_same_error.ec);
    CHECK(wrong.error().offset == the_same_error.offset);
}
