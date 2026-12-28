// The numbers of UTF-8: the ranges of the Unicode scalar values and the bits of each octet.
// https://www.rfc-editor.org/rfc/rfc3629 (section 3 and section 4)
#ifndef CBOR_DETAIL_RFC3629_HPP
#define CBOR_DETAIL_RFC3629_HPP

#include <cstddef>
#include <cstdint>

namespace cbor::detail::rfc3629
{

inline constexpr char32_t last_character_of_one_octet = 0x7f;
inline constexpr char32_t last_character_of_two_octets = 0x7ff;
inline constexpr char32_t last_character_of_three_octets = 0xffff;
inline constexpr char32_t last_character_of_four_octets = 0x10ffff;
inline constexpr char32_t first_surrogate = 0xd800;
inline constexpr char32_t last_surrogate = 0xdfff;

inline constexpr std::size_t most_octets_of_a_character = 4;

inline constexpr std::uint8_t first_octet_of_two = 0b1100'0000;
inline constexpr std::uint8_t first_octet_of_three = 0b1110'0000;
inline constexpr std::uint8_t first_octet_of_four = 0b1111'0000;
inline constexpr std::uint8_t first_octet_of_none = 0b1111'1000;
inline constexpr std::uint8_t tail_octet = 0b1000'0000;
inline constexpr std::uint8_t bits_of_a_tail_octet = 0b0011'1111;
inline constexpr unsigned count_of_bits_of_a_tail_octet = 6;

} // namespace cbor::detail::rfc3629

#endif
