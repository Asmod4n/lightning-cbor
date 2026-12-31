// The characters of the diagnostic notation, and the blank space between its tokens, which holds the
// comments. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29#section-5.1
#ifndef CBOR_SRC_EDN_CHARACTERS_HPP
#define CBOR_SRC_EDN_CHARACTERS_HPP

#include <cbor/detail/characters_to_read.hpp>
#include <cbor/detail/rfc3629.hpp>
#include <cbor/detail/utf8.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace cbor::detail::edn
{

constexpr bool is_a_lowercase_letter(char c) noexcept
{
    return c >= 'a' && c <= 'z';
}
constexpr bool is_an_uppercase_letter(char c) noexcept
{
    return c >= 'A' && c <= 'Z';
}
constexpr bool is_a_character_of_a_word(char c) noexcept
{
    return is_a_lowercase_letter(c) || is_an_uppercase_letter(c) || is_a_decimal_digit(c) || c == '-';
}
constexpr bool is_ascii(char c) noexcept
{
    return to_uint8(c) < rfc3629::tail_octet;
}

struct blank_space {
    std::string_view characters;
    bool has_comments_in_slashes;
    bool has_comments_in_stars;
    bool ends_a_comment_with_the_text;
};
inline constexpr blank_space blank_of_the_notation{" \t\n\r", true, true, false};
inline constexpr blank_space blank_of_h{" \n", true, false, true};
inline constexpr blank_space blank_of_b64{" \n", false, false, true};

class characters_of_the_notation : public characters_to_read
{
  public:
    using characters_to_read::characters_to_read;

    constexpr std::string_view take_the_character_of_several_octets() noexcept
    {
        return take(first_character_of(std::span<const char>{remaining()}).count_of_octets);
    }

    constexpr bool takes_the_characters_before(char stop, std::string_view control_characters) noexcept
    {
        for (;;) {
            take_while([stop, control_characters](char c) {
                return c != stop && is_ascii(c) &&
                       (!is_a_control_character(c) || control_characters.contains(c));
            });
            if (is_at(stop))
                return true;
            if (is_at_the_end() || is_ascii(remaining().front()) ||
                take_the_character_of_several_octets().empty()) [[unlikely]]
                return false;
        }
    }

    constexpr bool takes_the_blank_space(blank_space blank) noexcept
    {
        for (;;) {
            take_while([blank](char c) { return blank.characters.contains(c); });
            if (takes('#')) {
                if (!takes_the_characters_before('\n', blank.characters) &&
                    !(is_at_the_end() && blank.ends_a_comment_with_the_text)) [[unlikely]]
                    return false;
            } else if (blank.has_comments_in_slashes && takes('/')) {
                if (!takes_the_comment_behind_a_slash(blank)) [[unlikely]]
                    return false;
            } else {
                return true;
            }
        }
    }

  private:
    constexpr bool takes_the_comment_behind_a_slash(blank_space blank) noexcept
    {
        if (takes('*')) {
            if (!blank.has_comments_in_stars) [[unlikely]]
                return false;
            while (takes_the_characters_before('*', blank.characters)) {
                take_while([](char c) { return c == '*'; });
                if (takes('/'))
                    return true;
            }
            return false;
        }
        return !is_at('/') && takes_the_characters_before('/', blank.characters) && takes('/');
    }
};

constexpr std::optional<std::size_t> size_of_the_separator_at_the_start_of(std::string_view rest) noexcept
{
    characters_of_the_notation text{rest};
    if (!text.takes_the_blank_space(blank_of_the_notation))
        return 0;
    const bool has_a_blank = text.remaining().size() != rest.size();
    if (!text.takes(',') && !has_a_blank && !text.is_at_the_end()) [[unlikely]]
        return std::nullopt;
    const std::string_view behind_the_comma = text.remaining();
    const bool is_followed_by_blank_space = text.takes_the_blank_space(blank_of_the_notation);
    return rest.size() - (is_followed_by_blank_space ? text.remaining() : behind_the_comma).size();
}

} // namespace cbor::detail::edn

#endif
