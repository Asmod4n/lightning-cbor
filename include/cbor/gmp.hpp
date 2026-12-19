// The mpz_class of GMP as a data item of cbor::structs: a basic integer or a bignum (RFC 8949,
// section 3.4.3). A build with WITH_GMP includes this file.
// https://www.rfc-editor.org/rfc/rfc8949#section-3.4.3
// https://gmplib.org/manual/Integer-Special-Functions
#ifndef CBOR_GMP_HPP
#define CBOR_GMP_HPP

#include "core.hpp"

#include <gmpxx.h>

#if !defined(__SIZEOF_INT128__)
#error "cbor: the support for GMP needs a compiler with an integer of 128 bits"
#endif

namespace cbor::detail
{

template <> inline constexpr bool is_a_big_integer_of_a_library<mpz_class> = true;

static_assert(GMP_NAIL_BITS == 0 && std::has_unique_object_representations_v<mp_limb_t>,
              "cbor: every bit of a limb of GMP holds a bit of the number");

inline constexpr std::size_t bytes_of_a_limb = sizeof(mp_limb_t);
inline constexpr std::size_t greatest_count_of_limbs_of_an_mpz = std::numeric_limits<int>::max();
inline constexpr int base_two = 2;
inline constexpr int least_significant_word_first = -1;
inline constexpr int native_byte_order = 0;
inline constexpr std::size_t no_nail_bits = 0;

inline mp_limb_t
limb_of_at_most_its_count_of_bytes_in_network_byte_order(std::span<const std::byte> bytes) noexcept
{
    std::array<std::byte, bytes_of_a_limb> at_the_end_of_a_limb{};
    std::ranges::copy(bytes, std::span{at_the_end_of_a_limb}.last(bytes.size()).begin());
    const auto limb = std::bit_cast<mp_limb_t>(at_the_end_of_a_limb);
    return std::endian::native == std::endian::little ? std::byteswap(limb) : limb;
}

inline std::array<std::byte, bytes_of_a_limb> bytes_in_network_byte_order_of_the_limb(mp_limb_t limb) noexcept
{
    return std::bit_cast<std::array<std::byte, bytes_of_a_limb>>(
        std::endian::native == std::endian::little ? std::byteswap(limb) : limb);
}

// GMP gives its limbs as a pointer and counts them itself; these two functions are the one place that makes a
// std::span of them.
#if defined(__clang__)
#pragma clang unsafe_buffer_usage begin
#endif
inline std::span<mp_limb_t> limbs_to_write(mpz_class &number, std::size_t count_of_limbs) noexcept
{
    return std::span<mp_limb_t>{mpz_limbs_write(number.get_mpz_t(), static_cast<mp_size_t>(count_of_limbs)),
                                count_of_limbs};
}

inline std::span<const mp_limb_t> limbs_of(const mpz_class &number) noexcept
{
    return std::span<const mp_limb_t>{mpz_limbs_read(number.get_mpz_t()), mpz_size(number.get_mpz_t())};
}
#if defined(__clang__)
#pragma clang unsafe_buffer_usage end
#endif

// The limbs of the number are filled from its bytes, the least significant limb from the last bytes. GMP
// takes the leading limbs that are zero away. A number with more limbs than GMP counts does not fill it.
inline bool the_bytes_in_network_byte_order_fill_the_mpz(std::span<const std::byte> content,
                                                         mpz_class &number) noexcept
{
    if (content.empty()) [[unlikely]] {
        number = 0;
        return true;
    }
    const std::size_t count_of_limbs =
        content.size() / bytes_of_a_limb + (content.size() % bytes_of_a_limb != 0 ? 1U : 0U);
    if (count_of_limbs > greatest_count_of_limbs_of_an_mpz) [[unlikely]]
        return false;
    const std::span<mp_limb_t> limbs = limbs_to_write(number, count_of_limbs);
    const std::size_t bytes_of_the_top_limb = content.size() - (count_of_limbs - 1) * bytes_of_a_limb;
    limbs.back() =
        limb_of_at_most_its_count_of_bytes_in_network_byte_order(content.first(bytes_of_the_top_limb));
    std::ranges::copy(chunk<bytes_of_a_limb>(content.subspan(bytes_of_the_top_limb)) | std::views::reverse |
                          std::views::transform([](std::span<const std::byte> bytes_of_one_limb) {
                              return limb_of_at_most_its_count_of_bytes_in_network_byte_order(
                                  bytes_of_one_limb);
                          }),
                      limbs.begin());
    mpz_limbs_finish(number.get_mpz_t(), static_cast<mp_size_t>(count_of_limbs));
    return true;
}

// The value -1 - n is the complement of n (RFC 8949, section 3.4.3).
struct fills_an_mpz_class {
    mpz_class &destination;
    bool operator()(std::monostate) const noexcept { return false; }
    bool operator()(unsigned_bignum number) const noexcept
    {
        return the_bytes_in_network_byte_order_fill_the_mpz(bytes_in_network_byte_order_of(number),
                                                            destination);
    }
    bool operator()(negative_bignum value) const noexcept
    {
        const auto number = static_cast<unsigned_bignum>(~value);
        const bool is_filled =
            the_bytes_in_network_byte_order_fill_the_mpz(bytes_in_network_byte_order_of(number), destination);
        mpz_com(destination.get_mpz_t(), destination.get_mpz_t());
        return is_filled;
    }
    bool operator()(const bignum_content &content) const noexcept
    {
        if (!the_bytes_in_network_byte_order_fill_the_mpz(content.bytes, destination)) [[unlikely]]
            return false;
        if (content.is_negative)
            mpz_com(destination.get_mpz_t(), destination.get_mpz_t());
        return true;
    }
};

template <byte B> cursor<B> read(cursor<B> at, mpz_class &value) noexcept
{
    bignum found;
    cursor<B> next = read(std::move(at), found);
    if (!next || !std::visit(fills_an_mpz_class{value}, found.value())) [[unlikely]]
        return {};
    return next;
}

// A value that fits a basic integer is written as one, as the preferred serialization demands (RFC 8949,
// sections 3.4.3 and 4.1); every other value is a bignum whose byte string has no leading zero byte.
template <class S> void append(S &sink, const mpz_class &value)
{
    const bool is_negative = mpz_sgn(value.get_mpz_t()) < 0;
    mpz_class complement;
    if (is_negative)
        mpz_com(complement.get_mpz_t(), value.get_mpz_t());
    const mpz_class &number = is_negative ? complement : value;
    if (mpz_sizeinbase(number.get_mpz_t(), base_two) <= bits_of_64_bits) {
        std::uint64_t argument = 0;
        mpz_export(&argument, nullptr, least_significant_word_first, sizeof(argument), native_byte_order,
                   no_nail_bits, number.get_mpz_t());
        sink.put_head(head_in_shortest_form(
            is_negative ? major_type::negative_integer : major_type::unsigned_integer, argument));
        return;
    }
    const std::span<const mp_limb_t> limbs = limbs_of(number);
    const std::size_t leading_zero_bytes =
        static_cast<std::size_t>(std::countl_zero(limbs.back())) / rfc8949::bits_of_a_byte;
    sink.put_head(head_in_shortest_form(major_type::tag,
                                        is_negative ? tag_of_a_negative_bignum : tag_of_an_unsigned_bignum));
    sink.put_head(
        head_in_shortest_form(major_type::byte_string, limbs.size() * bytes_of_a_limb - leading_zero_bytes));
    const std::array<std::byte, bytes_of_a_limb> bytes_of_the_top_limb =
        bytes_in_network_byte_order_of_the_limb(limbs.back());
    sink.put(std::span<const std::byte>{bytes_of_the_top_limb}.subspan(leading_zero_bytes));
    for (const mp_limb_t limb : limbs.first(limbs.size() - 1) | std::views::reverse)
        sink.put(bytes_in_network_byte_order_of_the_limb(limb));
}

} // namespace cbor::detail

#endif
