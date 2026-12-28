// The names and the numbers of RFC 8949 (CBOR), section 3. This file holds no logic.
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_DETAIL_RFC8949_HPP
#define CBOR_DETAIL_RFC8949_HPP

#include <cstddef>
#include <cstdint>

namespace cbor::detail::rfc8949
{

enum class major_type : std::uint8_t {
    unsigned_integer = 0,
    negative_integer = 1,
    byte_string = 2,
    text_string = 3,
    array = 4,
    map = 5,
    tag = 6,
    simple_or_float = 7,
};

inline constexpr unsigned bits_of_additional_information = 5;
inline constexpr std::uint8_t mask_of_additional_information = 0x1f;
inline constexpr std::uint8_t least_information_with_following_bytes = 24;
inline constexpr std::uint8_t greatest_information_with_following_bytes = 27;
inline constexpr std::uint8_t information_of_indefinite_length = 31;
inline constexpr std::uint8_t information_of_false = 20;
inline constexpr std::uint8_t information_of_true = 21;
inline constexpr std::uint8_t information_of_null = 22;
inline constexpr std::uint8_t information_of_undefined = 23;
inline constexpr std::uint8_t information_of_a_simple_value_in_a_following_byte = 24;
inline constexpr std::uint64_t least_simple_value_in_a_following_byte = 32;
inline constexpr std::uint8_t information_of_half_precision = 25;
inline constexpr std::uint8_t information_of_single_precision = 26;
inline constexpr std::uint8_t information_of_double_precision = 27;
inline constexpr std::size_t size_of_initial_byte = 1;
inline constexpr unsigned bits_of_a_byte = 8;
inline constexpr std::uint64_t mask_of_a_byte = 0xff;

} // namespace cbor::detail::rfc8949

#endif
