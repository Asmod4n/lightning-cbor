// The characters of a text that a reader takes one after the other, and the escapes of JSON (RFC 8259,
// section 7). The reader of a path and the reader of the diagnostic notation stand on it.
// https://www.rfc-editor.org/rfc/rfc8259#section-7
#ifndef CBOR_DETAIL_CHARACTERS_TO_READ_HPP
#define CBOR_DETAIL_CHARACTERS_TO_READ_HPP

#include "bytes.hpp"
#include "rfc3629.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace cbor::detail
{

inline constexpr int base_ten = 10;
inline constexpr int base_sixteen = 16;
inline constexpr std::size_t digits_of_an_escape = 4;
inline constexpr unsigned bits_of_a_low_surrogate = 10;
inline constexpr char32_t first_low_surrogate = 0xdc00;
inline constexpr char32_t first_character_of_two_surrogates = 0x10000;
inline constexpr char32_t first_printable_character = 0x20;

constexpr bool is_a_decimal_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}
constexpr bool is_a_hexadecimal_digit(char c) noexcept
{
    return is_a_decimal_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
constexpr bool is_a_control_character(char c) noexcept
{
    return to_uint8(c) < first_printable_character;
}

template <class Number, class... Format>
constexpr std::errc number_of_the_digits(std::string_view digits, Number &number, Format... format) noexcept
{
    return std::from_chars(std::to_address(digits.begin()), std::to_address(digits.end()), number, format...)
        .ec;
}

struct form_of_an_escape {
    char quote;
    bool has_a_slash;
    bool has_a_number_in_braces;
};

class characters_to_read
{
  public:
    constexpr explicit characters_to_read(std::string_view text) noexcept : rest{text} {}
    constexpr std::string_view remaining() const noexcept { return rest; }
    constexpr bool is_at_the_end() const noexcept { return rest.empty(); }
    constexpr bool is_at(char c) const noexcept { return rest.starts_with(c); }

    constexpr bool takes(char c) noexcept
    {
        const bool is_there = rest.starts_with(c);
        rest.remove_prefix(is_there ? 1 : 0);
        return is_there;
    }
    constexpr bool takes(std::string_view token) noexcept
    {
        const bool is_there = rest.starts_with(token);
        rest.remove_prefix(is_there ? token.size() : 0);
        return is_there;
    }
    constexpr std::string_view take(std::size_t count) noexcept
    {
        const std::string_view taken{std::span<const char>{rest}.first(count)};
        rest.remove_prefix(count);
        return taken;
    }
    template <class Predicate> constexpr std::string_view take_while(Predicate predicate) noexcept
    {
        const auto end = std::ranges::find_if_not(rest, predicate);
        const std::string_view taken{rest.begin(), end};
        rest.remove_prefix(taken.size());
        return taken;
    }
    template <class Number> constexpr std::optional<Number> take_the_number_without_leading_zeros() noexcept
    {
        Number number = 0;
        const std::string_view digits = take_while(is_a_decimal_digit);
        if ((digits.starts_with('0') && digits.size() > 1) ||
            number_of_the_digits(digits, number, base_ten) != std::errc{}) [[unlikely]]
            return std::nullopt;
        return number;
    }
    constexpr std::optional<unsigned> take_the_number_of(std::size_t count_of_digits) noexcept
    {
        unsigned number = 0;
        if (rest.size() < count_of_digits) [[unlikely]]
            return std::nullopt;
        const std::string_view digits = take(count_of_digits);
        if (!std::ranges::all_of(digits, is_a_decimal_digit) ||
            number_of_the_digits(digits, number, base_ten) != std::errc{}) [[unlikely]]
            return std::nullopt;
        return number;
    }

    constexpr std::optional<char32_t> take_the_number_of_an_escape(form_of_an_escape form) noexcept
    {
        if (!takes('\\') || is_at_the_end()) [[unlikely]]
            return std::nullopt;
        if (takes('u'))
            return form.has_a_number_in_braces && is_at('{') ? take_the_number_in_braces()
                                                             : take_the_number_of_four_digits();
        const std::optional<char32_t> character = character_of_the_letter(rest.front(), form);
        rest.remove_prefix(character ? 1 : 0);
        return character;
    }

  private:
    static constexpr std::optional<char32_t> character_of_the_letter(char letter,
                                                                     form_of_an_escape form) noexcept
    {
        switch (letter) {
        case 'b':
            return U'\b';
        case 'f':
            return U'\f';
        case 'n':
            return U'\n';
        case 'r':
            return U'\r';
        case 't':
            return U'\t';
        case '\\':
            return U'\\';
        default:
            break;
        }
        if (letter == form.quote || (letter == '/' && form.has_a_slash))
            return char32_t{to_uint8(letter)};
        return std::nullopt;
    }

    static constexpr std::optional<char32_t> number_of_hexadecimal_digits(std::string_view digits) noexcept
    {
        std::uint32_t number = 0;
        if (number_of_the_digits(digits, number, base_sixteen) != std::errc{}) [[unlikely]]
            return std::nullopt;
        return char32_t{number};
    }

    constexpr std::optional<char32_t> take_the_number_in_braces() noexcept
    {
        take(1);
        const std::string_view digits = take_while(is_a_hexadecimal_digit);
        return takes('}') ? number_of_hexadecimal_digits(digits) : std::nullopt;
    }

    constexpr std::optional<char32_t> take_four_digits() noexcept
    {
        std::size_t count = 0;
        const std::string_view digits = take_while(
            [&count](char c) { return is_a_hexadecimal_digit(c) && count++ < digits_of_an_escape; });
        return digits.size() == digits_of_an_escape ? number_of_hexadecimal_digits(digits) : std::nullopt;
    }

    constexpr std::optional<char32_t> take_the_number_of_four_digits() noexcept
    {
        const std::optional<char32_t> first = take_four_digits();
        if (!first || *first < rfc3629::first_surrogate || *first >= first_low_surrogate)
            return first;
        if (!takes("\\u")) [[unlikely]]
            return std::nullopt;
        const std::optional<char32_t> second = take_four_digits();
        if (!second || *second < first_low_surrogate || *second > rfc3629::last_surrogate) [[unlikely]]
            return std::nullopt;
        return first_character_of_two_surrogates +
               ((*first - rfc3629::first_surrogate) << bits_of_a_low_surrogate) +
               (*second - first_low_surrogate);
    }

    std::string_view rest;
};

constexpr bool is_at_a_word(const characters_to_read &text) noexcept
{
    if (text.is_at_the_end())
        return false;
    const char next = text.remaining().front();
    return is_a_decimal_digit(next) || (next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') ||
           next == '_';
}

} // namespace cbor::detail

#endif
