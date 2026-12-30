// cbor::edn_stream_parser: it finds where the items of a stream end, and gives whole items to the reader of
// cbor::parse_edn. The characters are those of section 5.1 of the draft.
// https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29#section-5.1
#include "edn_common.hpp"

#include <cbor/detail/sink.hpp>
#include <cbor/edn.hpp>

#include <utility>

namespace cbor
{

namespace detail::edn
{

inline constexpr std::size_t open_brackets_of_a_simple_value = 1;
inline constexpr std::size_t greatest_depth_that_can_be_read =
    greatest_count_of_open_containers + open_brackets_of_a_simple_value;

constexpr place_in_the_notation moved_to(place_in_the_notation place, token_of_the_stream token) noexcept
{
    place.token = token;
    return place;
}

constexpr place_in_the_notation behind_an_opening(place_in_the_notation place) noexcept
{
    ++place.depth;
    return moved_to(place, place.depth > greatest_depth_that_can_be_read ? token_of_the_stream::fault
                                                                         : token_of_the_stream::none);
}

constexpr place_in_the_notation behind_a_closing(place_in_the_notation place,
                                                 token_of_the_stream next) noexcept
{
    if (place.depth == 0) [[unlikely]]
        return moved_to(place, token_of_the_stream::fault);
    --place.depth;
    return moved_to(place, next);
}

constexpr place_in_the_notation behind_a_character_of_the_structure(place_in_the_notation place,
                                                                    char c) noexcept
{
    switch (c) {
    case ' ':
    case '\t':
    case '\n':
    case '\r':
    case ',':
        return moved_to(place, token_of_the_stream::none);
    case '[':
    case '{':
    case '(':
        return behind_an_opening(place);
    case ']':
    case '}':
    case ')':
        return behind_a_closing(place, token_of_the_stream::none);
    case '"':
    case '\'':
        place.quote = c;
        return moved_to(place, token_of_the_stream::string);
    case '`':
        place.width_of_the_delimiter = 1;
        return moved_to(place, token_of_the_stream::raw_string_delimiter);
    case '/':
        return moved_to(place, token_of_the_stream::slash);
    case '#':
        return moved_to(place, token_of_the_stream::line_comment);
    case '<':
        return moved_to(place, token_of_the_stream::less_than);
    case '>':
        return moved_to(place, token_of_the_stream::greater_than);
    default:
        return moved_to(place, token_of_the_stream::word);
    }
}

constexpr place_in_the_notation behind_a_character_of_a_raw_string(place_in_the_notation place,
                                                                   char c) noexcept
{
    if (place.token == token_of_the_stream::raw_string_delimiter) {
        place.count_of_backquotes = 0;
        if (c != '`')
            return moved_to(place, token_of_the_stream::raw_string);
        ++place.width_of_the_delimiter;
        return moved_to(place, place.width_of_the_delimiter > greatest_count_of_backquotes
                                   ? token_of_the_stream::fault
                                   : token_of_the_stream::raw_string_delimiter);
    }
    if (c == '`') {
        ++place.count_of_backquotes;
        return moved_to(place, place.count_of_backquotes > place.width_of_the_delimiter
                                   ? token_of_the_stream::fault
                                   : token_of_the_stream::raw_string);
    }
    if (place.count_of_backquotes == place.width_of_the_delimiter)
        return behind_a_character_of_the_structure(place, c);
    place.count_of_backquotes = 0;
    return place;
}

constexpr place_in_the_notation behind(place_in_the_notation place, char c) noexcept
{
    switch (place.token) {
    case token_of_the_stream::none:
    case token_of_the_stream::word:
        return behind_a_character_of_the_structure(place, c);
    case token_of_the_stream::string:
        return c == '\\'          ? moved_to(place, token_of_the_stream::escape)
               : c == place.quote ? moved_to(place, token_of_the_stream::word)
                                  : place;
    case token_of_the_stream::escape:
        return moved_to(place, token_of_the_stream::string);
    case token_of_the_stream::raw_string_delimiter:
    case token_of_the_stream::raw_string:
        return behind_a_character_of_a_raw_string(place, c);
    case token_of_the_stream::slash:
        return moved_to(place, c == '/'   ? token_of_the_stream::fault
                               : c == '*' ? token_of_the_stream::star_comment
                                          : token_of_the_stream::slash_comment);
    case token_of_the_stream::slash_comment:
        return c == '/' ? moved_to(place, token_of_the_stream::none) : place;
    case token_of_the_stream::star_comment:
        return c == '*' ? moved_to(place, token_of_the_stream::star_in_a_comment) : place;
    case token_of_the_stream::star_in_a_comment:
        return c == '*' ? place
                        : moved_to(place,
                                   c == '/' ? token_of_the_stream::none : token_of_the_stream::star_comment);
    case token_of_the_stream::line_comment:
        return c == '\n' ? moved_to(place, token_of_the_stream::none) : place;
    case token_of_the_stream::less_than:
        return c == '<' ? behind_an_opening(place) : moved_to(place, token_of_the_stream::fault);
    case token_of_the_stream::greater_than:
        return c == '>' ? behind_a_closing(place, token_of_the_stream::word)
                        : moved_to(place, token_of_the_stream::fault);
    case token_of_the_stream::fault:
        break;
    }
    return place;
}

} // namespace detail::edn

template <detail::edn::byte_of_a_message B>
decode_result edn_stream_parser::write_characters(std::vector<B> &message, std::string_view block)
{
    using detail::edn::token_of_the_stream;
    if (error != errc{}) [[unlikely]]
        return {offset, error};
    detail::size_that_comes_back_after_a_throw<std::pmr::string> guard{characters};
    std::size_t place_behind_the_block = characters.size();
    characters.append(block);
    detail::edn::place_in_the_notation next = place;
    std::size_t size_of_the_whole_items = 0;
    for (const char c : block) {
        next = behind(next, c);
        ++place_behind_the_block;
        if (next.token == token_of_the_stream::fault ||
            (next.token == token_of_the_stream::none && next.depth == 0))
            size_of_the_whole_items = place_behind_the_block;
        if (next.token == token_of_the_stream::fault) [[unlikely]]
            break;
    }
    const decode_result result =
        read(message, std::string_view{std::span<const char>{characters}.first(size_of_the_whole_items)});
    guard.is_kept = true;
    place = next;
    if (result.ec != errc{}) [[unlikely]]
        characters.clear();
    else
        characters.erase(0, size_of_the_whole_items);
    return result;
}

template <detail::edn::byte_of_a_message B>
const decode_result edn_stream_parser::finish(std::vector<B> &message)
{
    const decode_result result =
        error != errc{} ? decode_result{offset, error} : read(message, std::string_view{characters});
    reset();
    return result;
}

void edn_stream_parser::reset() noexcept
{
    std::pmr::string{characters.get_allocator()}.swap(characters);
    place = {};
    before_the_next = {};
    offset = 0;
    error = {};
}

template <detail::edn::byte_of_a_message B>
decode_result edn_stream_parser::read(std::vector<B> &message, std::string_view text)
{
    if (text.empty())
        return {offset, errc{}};
    const detail::edn::end_of_the_items end =
        detail::edn::append_the_items_up_to_a_fault(message, text, before_the_next);
    before_the_next = end.before_the_next;
    offset += end.result.offset;
    error = end.result.ec;
    return {offset, error};
}

template decode_result edn_stream_parser::write_characters(std::vector<std::byte> &, std::string_view);
template decode_result edn_stream_parser::write_characters(std::vector<char> &, std::string_view);
template const decode_result edn_stream_parser::finish(std::vector<std::byte> &);
template const decode_result edn_stream_parser::finish(std::vector<char> &);

} // namespace cbor
