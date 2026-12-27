// cbor::diagnose: a data item as text in the diagnostic notation of CBOR (EDN), which its draft now calls
// CDN. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29 A floating-point number has an
// exponent where Number::toString of ECMA-262 gives it one.
// https://tc39.es/ecma262/#sec-numeric-types-number-tostring
#ifndef CBOR_EDN_HPP
#define CBOR_EDN_HPP

#include "core.hpp"

#include <charconv>
#include <cmath>
#include <functional>
#include <memory>

namespace cbor
{

namespace detail::edn
{

inline constexpr std::size_t greatest_count_of_open_containers = 128;
inline constexpr std::size_t greatest_count_of_characters_of_a_number = 32;
inline constexpr std::uint64_t items_of_a_pair = 2;
inline constexpr std::string_view hexadecimal_digits = "0123456789abcdef";
inline constexpr unsigned bits_of_a_hexadecimal_digit = 4;
inline constexpr std::uint8_t mask_of_a_hexadecimal_digit = 0xf;
inline constexpr std::uint8_t first_character_that_is_no_control_character = 0x20;
inline constexpr double least_number_with_no_exponent = 1e-6;
inline constexpr double least_large_number_with_an_exponent = 1e21;

struct open_container {
    major_type major;
    std::uint64_t items_of_the_whole;
    std::uint64_t items_left;
};

template <class Number, class... Format>
void append_the_characters_of(std::string &text, Number number, Format... format)
{
    std::array<char, greatest_count_of_characters_of_a_number> characters{};
    char *const first = std::to_address(characters.begin());
    const std::to_chars_result written =
        std::to_chars(first, std::to_address(characters.end()), number, format...);
    text.append(first, written.ptr);
}

constexpr void append_the_hexadecimal_digits_of(std::string &text, std::uint8_t octet)
{
    text.push_back(hexadecimal_digits[octet >> bits_of_a_hexadecimal_digit]);
    text.push_back(hexadecimal_digits[octet & mask_of_a_hexadecimal_digit]);
}

template <byte B>
constexpr void append_the_prefixed_literal(std::string &text, std::string_view prefix,
                                           std::span<const B> content)
{
    text.append(prefix);
    text.push_back('\'');
    for (const B octet : content)
        append_the_hexadecimal_digits_of(text, to_uint8(octet));
    text.push_back('\'');
}

inline void append_the_negative_integer(std::string &text, std::uint64_t argument)
{
    text.push_back('-');
    if (argument == std::numeric_limits<std::uint64_t>::max()) [[unlikely]] {
        constexpr std::string_view two_to_the_power_64 = "18446744073709551616";
        text.append(two_to_the_power_64);
        return;
    }
    append_the_characters_of(text, argument + 1);
}

inline void append_the_finite_number(std::string &text, double number)
{
    const std::size_t place_of_the_number = text.size();
    const double magnitude = std::abs(number);
    const bool has_an_exponent = magnitude != 0 && (magnitude < least_number_with_no_exponent ||
                                                    magnitude >= least_large_number_with_an_exponent);
    append_the_characters_of(text, number,
                             has_an_exponent ? std::chars_format::scientific : std::chars_format::fixed);
    if (text.find('.', place_of_the_number) == std::string::npos)
        text.insert(std::min(text.find('e', place_of_the_number), text.size()), ".0");
}

inline void append_the_floating_point_number(std::string &text, const head &found)
{
    const std::uint64_t bits = bits_of_double_precision(found);
    const double number = std::bit_cast<double>(bits);
    if (std::isfinite(number)) [[likely]]
        append_the_finite_number(text, number);
    else if (std::isinf(number))
        text.append(number < 0 ? "-Infinity" : "Infinity");
    else if (bits == std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN()))
        text.append("NaN");
    else
        append_the_prefixed_literal(
            text, "float", float_in_shortest_form(bits).used().subspan(rfc8949::size_of_initial_byte));
}

inline void append_the_simple_value_or_the_float(std::string &text, const head &found)
{
    if (is_a_floating_point_number(found)) {
        append_the_floating_point_number(text, found);
        return;
    }
    switch (found.argument) {
    case rfc8949::information_of_false:
        text.append("false");
        return;
    case rfc8949::information_of_true:
        text.append("true");
        return;
    case rfc8949::information_of_null:
        text.append("null");
        return;
    case rfc8949::information_of_undefined:
        text.append("undefined");
        return;
    default:
        text.append("simple(");
        append_the_characters_of(text, found.argument);
        text.push_back(')');
    }
}

constexpr bool stands_for_itself_in_a_string(std::uint8_t octet) noexcept
{
    return octet >= first_character_that_is_no_control_character && octet < rfc3629::tail_octet &&
           octet != '"' && octet != '\\';
}

constexpr void append_the_escape_of(std::string &text, std::uint8_t octet)
{
    text.push_back('\\');
    switch (octet) {
    case '"':
        text.push_back('"');
        return;
    case '\\':
        text.push_back('\\');
        return;
    case '\b':
        text.push_back('b');
        return;
    case '\f':
        text.push_back('f');
        return;
    case '\n':
        text.push_back('n');
        return;
    case '\r':
        text.push_back('r');
        return;
    case '\t':
        text.push_back('t');
        return;
    default:
        text.append("u00");
        append_the_hexadecimal_digits_of(text, octet);
    }
}

template <byte B>
constexpr bool the_utf8_is_appended_as_a_string(std::string &text, std::span<const B> content)
{
    text.push_back('"');
    while (!content.empty()) {
        const auto first_other = std::ranges::find_if_not(
            content, [](B octet) { return stands_for_itself_in_a_string(to_uint8(octet)); });
        const auto count_that_stands_for_itself = static_cast<std::size_t>(first_other - content.begin());
        text.append_range(view_as<char>(content.first(count_that_stands_for_itself)));
        content = content.subspan(count_that_stands_for_itself);
        if (content.empty())
            break;
        const character_and_its_octets first = first_character_of(content);
        if (first.count_of_octets == 0) [[unlikely]]
            return false;
        if (first.count_of_octets == 1)
            append_the_escape_of(text, to_uint8(content.front()));
        else
            text.append_range(view_as<char>(content.first(first.count_of_octets)));
        content = content.subspan(first.count_of_octets);
    }
    text.push_back('"');
    return true;
}

template <byte B> constexpr bool fits_no_basic_integer(std::span<const B> content_of_a_bignum) noexcept
{
    return content_of_a_bignum.size() > sizeof(std::uint64_t) && to_uint8(content_of_a_bignum.front()) != 0;
}

#if defined(WITH_GMP)
template <byte B>
bool the_bignum_is_appended_in_decimal(std::string &text, std::span<const B> content, bool is_negative)
{
    mpz_class number;
    if (!fits_no_basic_integer(content) ||
        !the_number_and_its_sign_fill_the_mpz(view_as<std::byte>(content), is_negative, number)) [[unlikely]]
        return false;
    text.append(number.get_str());
    return true;
}
#elif defined(__SIZEOF_INT128__)
constexpr void append_the_decimal_digits_of(std::string &text, unsigned_integer_of_128_bits number)
{
    constexpr std::size_t digits_of_the_greatest_number = 39;
    constexpr unsigned base_of_a_decimal_number = 10;
    std::array<char, digits_of_the_greatest_number> digits{};
    for (char &digit : digits | std::views::reverse) {
        digit = static_cast<char>('0' + static_cast<int>(number % base_of_a_decimal_number));
        number /= base_of_a_decimal_number;
    }
    text.append_range(digits | std::views::drop_while([](char digit) { return digit == '0'; }));
}

template <byte B>
constexpr bool the_bignum_is_appended_in_decimal(std::string &text, std::span<const B> content,
                                                 bool is_negative)
{
    unsigned_integer_of_128_bits number = 0;
    if (!fits_no_basic_integer(content) ||
        !the_content_of_the_bignum_gives_the_number(content, content, number) ||
        (is_negative && number == ~unsigned_integer_of_128_bits{0})) [[unlikely]]
        return false;
    if (is_negative)
        text.push_back('-');
    append_the_decimal_digits_of(text, is_negative ? number + 1 : number);
    return true;
}
#else
template <byte B>
constexpr bool the_bignum_is_appended_in_decimal(std::string &, std::span<const B>, bool) noexcept
{
    return false;
}
#endif

template <byte B>
constexpr cursor<B> read_the_bignum_behind_the_tag(cursor<B> behind_the_tag,
                                                   std::span<const B> &content) noexcept
{
    head of_the_bytes{};
    cursor<B> next = read_head(std::move(behind_the_tag), of_the_bytes);
    if (!next || of_the_bytes.major != major_type::byte_string)
        return {};
    front_and_rest<B> parts = split_at(std::move(next), of_the_bytes.argument);
    content = parts.front();
    return parts.rest();
}

constexpr char character_that_opens(major_type container) noexcept
{
    return container == major_type::array ? '[' : container == major_type::map ? '{' : '(';
}
constexpr char character_that_closes(major_type container) noexcept
{
    return container == major_type::array ? ']' : container == major_type::map ? '}' : ')';
}

constexpr void append_what_stands_before_the_next_item(std::string &text, const open_container &container)
{
    const bool is_the_value_of_a_pair =
        container.major == major_type::map && container.items_left % items_of_a_pair != 0;
    if (is_the_value_of_a_pair)
        text.append(": ");
    else if (container.items_left != container.items_of_the_whole)
        text.append(", ");
}

constexpr open_container container_of(const head &found) noexcept
{
    const std::uint64_t items = found.major == major_type::tag ? 1
                                : found.major == major_type::map
                                    ? saturating_mul(found.argument, items_of_a_pair)
                                    : found.argument;
    return {found.major, items, items};
}

template <byte B>
cursor<B> append_the_data_item(std::string &text, cursor<B> at, std::span<const B> encoded,
                               report_of_the_error &report)
{
    std::array<open_container, greatest_count_of_open_containers> containers{};
    std::size_t count_of_open_containers = 0;
    do {
        const std::size_t place_of_the_head = place_in(encoded, at);
        head found{};
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
        switch (found.major) {
        case major_type::unsigned_integer:
            append_the_characters_of(text, found.argument);
            break;
        case major_type::negative_integer:
            append_the_negative_integer(text, found.argument);
            break;
        case major_type::byte_string:
        case major_type::text_string: {
            front_and_rest<B> content =
                split_at_or_report_the_end(std::move(at), found.argument, encoded, report);
            if (!content.rest()) [[unlikely]]
                return {};
            if (found.major == major_type::byte_string) {
                append_the_prefixed_literal(text, "h", content.front());
            } else if (!the_utf8_is_appended_as_a_string(text, content.front())) [[unlikely]] {
                report(errc::invalid_utf8, place_of_the_head);
                return {};
            }
            at = content.rest();
            break;
        }
        case major_type::simple_or_float:
            if (is_a_reserved_two_byte_encoding_of_a_simple_value(found)) [[unlikely]] {
                report(errc::not_well_formed, place_of_the_head);
                return {};
            }
            append_the_simple_value_or_the_float(text, found);
            break;
        case major_type::tag:
            if (is_the_tag_of_a_bignum(found)) {
                std::span<const B> content;
                cursor<B> behind_the_bignum = read_the_bignum_behind_the_tag(at, content);
                if (behind_the_bignum && the_bignum_is_appended_in_decimal(
                                             text, content, found.argument == tag_of_a_negative_bignum)) {
                    at = std::move(behind_the_bignum);
                    break;
                }
            }
            append_the_characters_of(text, found.argument);
            [[fallthrough]];
        case major_type::array:
        case major_type::map:
            if (count_of_open_containers == containers.size()) [[unlikely]] {
                report(errc::nested_too_deep, place_of_the_head);
                return {};
            }
            ++count_of_open_containers;
            std::span{containers}.first(count_of_open_containers).back() = container_of(found);
            text.push_back(character_that_opens(found.major));
            break;
        }
        while (count_of_open_containers != 0) {
            open_container &innermost = std::span{containers}.first(count_of_open_containers).back();
            if (innermost.items_left != 0) {
                append_what_stands_before_the_next_item(text, innermost);
                --innermost.items_left;
                break;
            }
            text.push_back(character_that_closes(innermost.major));
            --count_of_open_containers;
        }
    } while (count_of_open_containers != 0);
    return at;
}

template <byte B>
bool the_bytes_stand_in_the_text(std::span<const B> encoded, const std::string &text) noexcept
{
    const std::span<const char> bytes = view_as<char>(encoded);
    const std::less<const char *> stands_before;
    return !bytes.empty() && stands_before(std::to_address(bytes.begin()), std::to_address(text.end())) &&
           stands_before(std::to_address(text.begin()), std::to_address(bytes.end()));
}

} // namespace detail::edn

/// Appends the first data item of `encoded` to `text` in the diagnostic notation of CBOR (EDN), and reads no
/// byte after the item. After a success, the offset is the count of bytes that the item took. After an error,
/// the offset is the place of the error in `encoded`, and `text` holds what it held before; the same holds
/// after an exception. A floating-point number always has a point, such as `5.0`, so it is told apart from an
/// integer. A byte string is `h'...'`, a NaN with a payload is `float'...'`, and a tag is its number before
/// the content in parentheses. A bignum that fits 128 bits is a decimal number, and in a build `WITH_GMP` a
/// bignum of any size is one; every other bignum is `2(h'...')` or `3(h'...')`. A key that a map holds twice
/// is written twice. A text that is not UTF-8 is `errc::invalid_utf8`, and more than 128 arrays, maps and
/// tags inside each other are `errc::nested_too_deep`. It throws `std::invalid_argument` where `encoded` lies
/// in `text`.
template <range_of_bytes R> decode_result diagnose(std::string &text, const R &encoded)
{
    const auto bytes = detail::bytes_of(encoded);
    if (detail::edn::the_bytes_stand_in_the_text(bytes, text)) [[unlikely]]
        detail::throw_invalid_argument("cbor: diagnose does not read bytes that stand in its own text");
    detail::size_that_comes_back_after_a_throw<std::string> guard{text, text.size()};
    detail::report_of_the_error report;
    const auto end = detail::edn::append_the_data_item(text, detail::start_at(bytes), bytes, report);
    if (!end) [[unlikely]]
        return report.found;
    guard.is_kept = true;
    return {bytes.size() - end.remaining(), errc{}};
}

} // namespace cbor

#endif
