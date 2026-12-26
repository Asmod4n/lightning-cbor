#include "numbers.hpp"

#if defined(__SIZEOF_INT128__)
namespace
{

__extension__ typedef unsigned __int128 unsigned_128;
__extension__ typedef __int128 signed_128;
constexpr unsigned_128 two_to_the_64 = static_cast<unsigned_128>(1) << 64;
constexpr unsigned_128 two_to_the_127 = static_cast<unsigned_128>(1) << 127;
constexpr unsigned_128 greatest_unsigned = ~static_cast<unsigned_128>(0);
constexpr signed_128 least_signed = static_cast<signed_128>(two_to_the_127);

static_assert(holds_at_compile_time(greatest_unsigned) && holds_at_compile_time(two_to_the_64 - 1));
static_assert(holds_at_compile_time(least_signed) && holds_at_compile_time(~least_signed));

// RFC 8949, section 3.4.3: tag 2 or 3 and a byte string that holds the number in network byte order. The
// initial byte of the tag comes from a bignum that the library wrote.
bytes bignum_item(bool is_negative, const bytes &content)
{
    return ways::joined(
        ways::the_first(1, encoded(is_negative ? least_signed : static_cast<signed_128>(two_to_the_64))),
        encoded(content));
}

// The value of the bignum, or the reason why there is none, for one item and for each cut of it.
void a_bignum_reads(const bytes &item, const auto &expected)
{
    cbor::bignum number;
    const auto r = cbor::structs::decode(item, number);
    CHECK(r);
    CHECK(r.offset == item.size());
    using held = std::remove_cvref_t<decltype(expected)>;
    REQUIRE(std::holds_alternative<held>(number.value()));
    CHECK((std::get<held>(number.value()) == expected));
    for (std::size_t count = 0; count < item.size(); ++count) {
        const bytes cut = ways::the_first(count, item);
        const auto refused = cbor::structs::decode(cut, number);
        CHECK(refused.ec == errc::unexpected_end);
        CHECK(std::holds_alternative<std::monostate>(number.value()));
    }
}

struct ledger {
    unsigned_128 total;
    std::optional<signed_128> change;
    bool operator==(const ledger &) const = default;
};

} // namespace

TEST_CASE("an integer of 128 bits is a basic integer where it fits 64 bits, and a bignum above")
{
    CHECK(every_way_of_structs(static_cast<unsigned_128>(5)) == encoded(std::uint8_t{5}));
    CHECK(every_way_of_structs(two_to_the_64 - 1) == encoded(greatest<std::uint64_t>));
    CHECK(every_way_of_structs(static_cast<signed_128>(-5)) == encoded(std::int8_t{-5}));
    CHECK(every_way_of_structs(-static_cast<signed_128>(two_to_the_64)).size() == 9);
    const bytes all_ones(16, std::byte{255});
    CHECK(every_way_of_structs(greatest_unsigned) == bignum_item(false, all_ones));
    bytes the_first_bit_is_zero = all_ones;
    the_first_bit_is_zero.front() >>= 1;
    CHECK(every_way_of_structs(least_signed) == bignum_item(true, the_first_bit_is_zero));
    CHECK(every_way_of_structs(~least_signed) == bignum_item(false, the_first_bit_is_zero));
    every_way_of_structs(ledger{greatest_unsigned, least_signed});
    every_way_of_structs(ledger{two_to_the_64, std::nullopt});
    // It is an array of items, because RFC 8746 has no element of 128 bits.
    CHECK(every_way_of_structs(std::vector<unsigned_128>{1, two_to_the_64}) ==
          encoded(std::tuple<std::uint8_t, unsigned_128>{1, two_to_the_64}));

    // Section 3.4.3: a decoder must take leading zeros, and an empty byte string is zero.
    bytes with_a_zero = ways::joined(bytes{std::byte{0}}, all_ones);
    structs_read(bignum_item(false, with_a_zero), greatest_unsigned);
    structs_read(bignum_item(false, {}), unsigned_128{0});
    const bytes above_128_bits(17, std::byte{255});
    structs_refuse<unsigned_128>(bignum_item(false, above_128_bits), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(bignum_item(false, all_ones), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(bignum_item(true, all_ones), errc::result_out_of_range, 0, 7);
    structs_refuse<signed_128>(encoded(two_to_the_127), errc::result_out_of_range, 0, 7);
    structs_refuse<unsigned_128>(bignum_item(true, all_ones), errc::incorrect_type, 0, 7);
    structs_refuse<unsigned_128>(encoded(std::int8_t{-5}), errc::incorrect_type, 0, 7);
    // The content of the tag must be a byte string.
    const bytes text_behind_the_tag =
        ways::joined(ways::the_first(1, encoded(two_to_the_64)), encoded(std::string{"12"}));
    structs_refuse<unsigned_128>(text_behind_the_tag, errc::incorrect_type, 1, 7);
}

TEST_CASE(
    "a cbor::bignum holds an integer of 128 bits where the number fits, and the bytes and the sign above")
{
    using cbor::negative_bignum, cbor::unsigned_bignum;
    a_bignum_reads(encoded(std::uint8_t{5}), unsigned_bignum{5});
    a_bignum_reads(encoded(std::int8_t{-5}), negative_bignum{-5});
    a_bignum_reads(encoded(greatest_unsigned), unsigned_bignum{greatest_unsigned});
    a_bignum_reads(encoded(least_signed), negative_bignum{least_signed});
    a_bignum_reads(encoded(two_to_the_127), unsigned_bignum{two_to_the_127});
    a_bignum_reads(bignum_item(false, {}), unsigned_bignum{0});
    const bytes all_ones(16, std::byte{255});
    a_bignum_reads(bignum_item(false, ways::joined(bytes{std::byte{0}}, all_ones)),
                   unsigned_bignum{greatest_unsigned});

    // The declaration says that a number that fits neither type gives its bytes and its sign.
    const auto its_bytes = [](const cbor::bignum &number) {
        REQUIRE(std::holds_alternative<cbor::bignum_content>(number.value()));
        const cbor::bignum_content content = std::get<cbor::bignum_content>(number.value());
        return std::pair{content.is_negative, bytes(content.bytes.begin(), content.bytes.end())};
    };
    bytes above_128_bits(17, std::byte{255});
    above_128_bits.back() = std::byte{7};
    cbor::bignum a, b, c, d;
    const bytes positive = bignum_item(false, above_128_bits);
    const bytes positive_again = positive;
    const bytes negative = bignum_item(true, above_128_bits);
    const bytes below_the_least = bignum_item(true, all_ones);
    REQUIRE(cbor::structs::decode(positive, a));
    REQUIRE(cbor::structs::decode(positive_again, b));
    REQUIRE(cbor::structs::decode(negative, c));
    REQUIRE(cbor::structs::decode(below_the_least, d));
    CHECK((its_bytes(a) == std::pair{false, above_128_bits}));
    CHECK((its_bytes(c) == std::pair{true, above_128_bits}));
    CHECK((its_bytes(d) == std::pair{true, all_ones}));
    CHECK(a == b);
    CHECK(a != c);

    // It stands where a data item stands, and an owning keeps its bytes alive.
    std::vector<cbor::bignum> several;
    const bytes of_two = encoded(std::vector<unsigned_128>{1, greatest_unsigned});
    REQUIRE(cbor::structs::decode(of_two, several));
    CHECK((std::get<unsigned_bignum>(several.back().value()) == greatest_unsigned));
    cbor::owning<cbor::bignum> kept;
    REQUIRE(cbor::structs::decode(bytes(positive), kept));
    CHECK((its_bytes(*kept) == std::pair{false, above_128_bits}));
}
#endif
