// What the reader and the writer of the literal ip share: draft-ietf-cbor-edn-literals-29, section 3.3, and
// RFC 9164. https://www.rfc-editor.org/rfc/rfc9164
#ifndef CBOR_SRC_EDN_IP_HPP
#define CBOR_SRC_EDN_IP_HPP

#include <cbor/detail/bytes.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace cbor::detail::edn
{

inline constexpr std::uint64_t tag_of_ipv4 = 52;
inline constexpr std::uint64_t tag_of_ipv6 = 54;
inline constexpr std::size_t bytes_of_an_ipv4_address = 4;
inline constexpr std::size_t bytes_of_an_ipv6_address = 16;
inline constexpr std::size_t bits_of_an_octet = std::numeric_limits<std::uint8_t>::digits;

constexpr bool every_bit_behind_the_prefix_is_zero(std::span<const std::byte> address,
                                                   std::size_t length_of_the_prefix) noexcept
{
    std::size_t bits_left = length_of_the_prefix;
    return std::ranges::all_of(address, [&bits_left](std::byte octet) {
        const std::size_t bits_of_the_prefix = std::min(bits_left, bits_of_an_octet);
        bits_left -= bits_of_the_prefix;
        const unsigned behind_the_prefix =
            unsigned{std::numeric_limits<std::uint8_t>::max()} >> bits_of_the_prefix;
        return (std::to_integer<unsigned>(octet) & behind_the_prefix) == 0;
    });
}

} // namespace cbor::detail::edn

#endif
