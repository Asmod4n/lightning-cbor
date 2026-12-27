#include "pets.hpp"

namespace
{

static_assert(holds_at_compile_time(std::variant<std::uint64_t, std::string>{std::string{"a"}}));

} // namespace

// The major types stand in RFC 8949, section 3.1, and the simple values and floats of major type 7 in
// section 3.3.
TEST_CASE("the head of an item selects an alternative with no tag")
{
    using any_item = std::variant<std::uint64_t, std::int64_t, bytes, std::string, std::vector<std::string>,
                                  size, snail, bool, std::nullptr_t, double, cbor::simple_value>;
    const any_item before{std::string{"before"}};
    CHECK(every_way_of_structs(any_item{std::uint64_t{24}}, before) == encoded(24));
    CHECK(every_way_of_structs(any_item{std::int64_t{-500}}, before) == encoded(-500));
    CHECK(every_way_of_structs(any_item{bytes(2)}, before) == encoded(bytes(2)));
    CHECK(every_way_of_structs(any_item{std::string{"text"}}) == encoded(std::string{"text"}));
    CHECK(every_way_of_structs(any_item{std::vector<std::string>{"a"}}, before) ==
          encoded(std::vector<std::string>{"a"}));
    CHECK(every_way_of_structs(any_item{size{2, -1}}, before) == encoded(size{2, -1}));
    CHECK(every_way_of_structs(any_item{snail{3}}, before) == encoded(snail{3}));
    CHECK(every_way_of_structs(any_item{true}, before) == encoded(true));
    CHECK(every_way_of_structs(any_item{nullptr}, before) == encoded(nullptr));
    CHECK(every_way_of_structs(any_item{1.5}, before) == encoded(1.5));
    CHECK(every_way_of_structs(any_item{cbor::simple_value{std::uint8_t{255}}}, before) ==
          encoded(cbor::simple_value{std::uint8_t{255}}));

    using number_or_text = std::variant<std::uint64_t, std::string>;
    using number_or_list = std::variant<std::uint64_t, std::vector<std::uint64_t>>;
    structs_refuse<number_or_text>(encoded(1.5), errc::incorrect_type, 0, "before");
    structs_refuse<number_or_text>(ways::the_first(2, encoded(70000)), errc::unexpected_end, 2, "before");
    structs_refuse<std::vector<number_or_text>>(encoded(std::tuple<int, double>{1, 2.5}),
                                                errc::incorrect_type, 2, {"before"});
    structs_refuse<number_or_list>(encoded(std::tuple<int, std::string>{1, "x"}), errc::incorrect_type, 2,
                                   7U);
}

// CBOR writes a signed value of 0 or more with major type 0, so that one reads back as the unsigned
// alternative.
TEST_CASE("an integer selects the unsigned alternative, or the signed one where only that one holds it")
{
    using number = std::variant<std::int64_t, std::uint64_t>;
    using limits = std::numeric_limits<std::int64_t>;
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    structs_read(encoded(number{std::int64_t{5}}), number{std::uint64_t{5}});
    structs_read(encoded(-1), number{std::int64_t{-1}});
    structs_read(encoded(limits::min()), number{limits::min()});
    structs_read(encoded(greatest), number{greatest});
    using only_signed = std::variant<std::int64_t, std::string>;
    structs_read(encoded(7U), only_signed{std::int64_t{7}});
    structs_refuse<only_signed>(encoded(greatest), errc::result_out_of_range, 0, "before");
    using small = std::variant<std::uint8_t, std::int16_t>;
    structs_read(encoded(255), small{std::uint8_t{255}});
    structs_read(encoded(256), small{std::int16_t{256}});
    structs_read(encoded(-128), small{std::int16_t{-128}});
    structs_refuse<small>(encoded(40000), errc::result_out_of_range, 0, std::uint8_t{7});
    structs_refuse<small>(encoded(-40000), errc::result_out_of_range, 0, std::uint8_t{7});
}
