// cbor::edn::at_path: the walk over a text of the diagnostic notation to the item that a path names (RFC
// 9535, section 2). It makes no message of what it passes. https://www.rfc-editor.org/rfc/rfc9535#section-2
#include "edn_characters.hpp"
#include "edn_common.hpp"

#include <cbor/detail/path_walk.hpp>
#include <cbor/detail/read.hpp>
#include <cbor/edn_path.hpp>
#include <cbor/parse_edn.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <tuple>
#include <vector>

namespace cbor::detail::edn
{

inline constexpr std::string_view characters_of_the_structure = "[]{}()<>\"'`#/";
inline constexpr std::string_view characters_between_two_items = " \t\n\r,:";

constexpr bool is_a_character_inside_an_item(char c) noexcept
{
    return !characters_of_the_structure.contains(c) && !characters_between_two_items.contains(c);
}
constexpr bool is_no_character_of_the_structure(char c) noexcept
{
    return !characters_of_the_structure.contains(c);
}
using places_of_the_characters = std::array<bool, std::size_t{std::numeric_limits<std::uint8_t>::max()} + 1>;
template <class Predicate> consteval places_of_the_characters characters_with(Predicate predicate)
{
    places_of_the_characters places{};
    for (unsigned octet = 0; bool &holds : places)
        holds = predicate(static_cast<char>(octet++));
    return places;
}
inline constexpr places_of_the_characters inside_an_item = characters_with(is_a_character_inside_an_item);
inline constexpr places_of_the_characters inside_a_container =
    characters_with(is_no_character_of_the_structure);
constexpr bool holds_for(const places_of_the_characters &places, char c) noexcept
{
    return *std::ranges::next(places.begin(), to_uint8(c));
}

std::optional<std::string_view> plain_text_between_quotes(std::string_view item) noexcept
{
    constexpr std::size_t count_of_the_quotes = 2;
    if (item.size() < count_of_the_quotes || !item.starts_with('"') || !item.ends_with('"'))
        return std::nullopt;
    std::span<const char> rest = std::span<const char>{item}.first(item.size() - 1).subspan(1);
    const std::string_view content{rest};
    while (!rest.empty()) {
        const char first = rest.front();
        const std::size_t count = first_character_of(rest).count_of_octets;
        if (count == 0 || first == '"' || first == '\\' || is_a_control_character(first))
            return std::nullopt;
        rest = rest.subspan(count);
    }
    return content;
}

decode_result error_of_the_text(std::string_view text, decode_result error_of_a_part)
{
    std::vector<std::byte> message;
    const decode_result read = append_the_items_of_the_text(message, text);
    return read.ec != errc{} ? read : error_of_a_part;
}

class walk_over_the_notation
{
  public:
    explicit walk_over_the_notation(std::string_view notation) noexcept : whole{notation}, text{notation} {}

    item_at_a_path read(std::string_view path, std::span<const segment> segments,
                        std::span<const path_argument> arguments)
    {
        for (; !segments.empty(); segments = segments.subspan(1)) {
            const segment &step = segments.front();
            const path_argument index =
                step.takes_an_argument ? arguments.front() : path_argument{step.index, true};
            if (!enters_the_item_of(path, step, index)) [[unlikely]]
                return stands_at_an_item_with_no_elements ? found(segments, arguments) : not_found();
            arguments = arguments.subspan(step.takes_an_argument ? 1 : 0);
        }
        return takes_the_blank_space() && takes_an_item() ? found({}, {}) : not_found();
    }

    first_item_of_a_text read_the_first()
    {
        if (!takes_the_blank_space() || !takes_an_item()) [[unlikely]]
            return {not_found(), 0};
        std::size_t start_of_the_next = place_of(text.remaining());
        if (!text.takes_the_blank_space(blank_of_the_notation))
            return {found({}, {}), start_of_the_next};
        const bool has_a_blank = place_of(text.remaining()) != start_of_the_next;
        if (!text.takes(',') && !has_a_blank && !text.is_at_the_end()) [[unlikely]] {
            fails_here();
            return {not_found(), 0};
        }
        start_of_the_next = place_of(text.remaining());
        if (text.takes_the_blank_space(blank_of_the_notation))
            start_of_the_next = place_of(text.remaining());
        return {found({}, {}), start_of_the_next};
    }

  private:
    item_at_a_path found(std::span<const segment> segments,
                         std::span<const path_argument> arguments) const noexcept
    {
        return {{place_of(item), errc{}}, item, segments, arguments};
    }
    item_at_a_path not_found() const
    {
        return {fault.ec == errc::path_not_found ? fault : error_of_the_text(whole, fault), {}, {}, {}};
    }

    std::size_t place_of(std::string_view rest) const noexcept
    {
        return static_cast<std::size_t>(rest.begin() - whole.begin());
    }
    bool fails_at(std::string_view rest, errc code) noexcept
    {
        fault = {place_of(rest), code};
        return false;
    }
    bool fails_here() noexcept
    {
        return fails_at(text.remaining(), text.is_at_the_end() ? errc::unexpected_end : errc::not_valid_edn);
    }

    bool takes_the_blank_space() noexcept
    {
        return text.takes_the_blank_space(blank_of_the_notation) || fails_here();
    }

    void takes_an_encoding_indicator() noexcept
    {
        if (text.takes('_'))
            text.take_while(is_a_character_of_a_word);
    }

    bool takes_the_tags() noexcept
    {
        for (;;) {
            characters_of_the_notation behind = text;
            if (behind.take_while(is_a_decimal_digit).empty())
                return true;
            if (behind.takes('_'))
                behind.take_while(is_a_character_of_a_word);
            if (!behind.takes('('))
                return true;
            text = behind;
            if (!takes_the_blank_space()) [[unlikely]]
                return false;
        }
    }

    bool enters_the_item_of(std::string_view path, const segment &step, path_argument index)
    {
        if (!takes_the_blank_space()) [[unlikely]]
            return false;
        const std::string_view text_at_the_container = text.remaining();
        if (!takes_the_tags()) [[unlikely]]
            return false;
        if (text.takes('{')) {
            takes_an_encoding_indicator();
            return enters_the_value_of(path, step, index, text_at_the_container);
        }
        if (text.takes('[')) {
            takes_an_encoding_indicator();
            return !step.is_a_name ? enters_the_element_of(index, text_at_the_container)
                                   : fails_at(text_at_the_container, errc::path_not_found);
        }
        text = characters_of_the_notation{text_at_the_container};
        stands_at_an_item_with_no_elements = takes_an_item();
        return false;
    }

    bool enters_the_value_of(std::string_view path, const segment &step, path_argument index,
                             std::string_view text_at_the_container)
    {
        for (;;) {
            if (!takes_the_blank_space()) [[unlikely]]
                return false;
            if (text.is_at('}'))
                return fails_at(text_at_the_container, errc::path_not_found);
            if (!takes_an_item()) [[unlikely]]
                return false;
            const std::string_view key = item;
            if (!takes_the_blank_space() || (!text.takes(':') && !fails_here()) || !takes_the_blank_space())
                [[unlikely]]
                return false;
            const std::optional<bool> is_selected = selects(path, step, index, key);
            if (!is_selected) [[unlikely]]
                return false;
            if (*is_selected)
                return true;
            if (!takes_an_item() || !takes_the_blank_space()) [[unlikely]]
                return false;
            text.takes(',');
        }
    }

    bool enters_the_element_of(path_argument index, std::string_view text_at_the_container) noexcept
    {
        std::uint64_t before = index.is_in_range ? static_cast<std::uint64_t>(index.index)
                                                 : std::numeric_limits<std::uint64_t>::max();
        if (index.is_in_range && index.index < 0) {
            const characters_of_the_notation text_at_the_first = text;
            std::uint64_t count = 0;
            if (!passes_the_elements(std::numeric_limits<std::uint64_t>::max(), count)) [[unlikely]]
                return false;
            before = count_of_elements_before(index.index, count);
            text = text_at_the_first;
        }
        std::uint64_t passed = 0;
        if (!passes_the_elements(before, passed)) [[unlikely]]
            return false;
        return !text.is_at(']') || fails_at(text_at_the_container, errc::path_not_found);
    }

    bool passes_the_elements(std::uint64_t most, std::uint64_t &passed) noexcept
    {
        for (passed = 0;; ++passed) {
            if (!takes_the_blank_space()) [[unlikely]]
                return false;
            if (passed == most || text.is_at(']'))
                return true;
            if (!takes_an_item() || !takes_the_blank_space()) [[unlikely]]
                return false;
            text.takes(',');
        }
    }

    std::optional<bool> selects(std::string_view path, const segment &step, path_argument index,
                                std::string_view key)
    {
        if (const std::optional<std::string_view> name = plain_text_between_quotes(key))
            return step.is_a_name && is_the_name(std::span<const char>{*name}, name_in(path, step));
        const char first = key.front();
        if (step.is_a_name && (is_a_decimal_digit(first) || first == '-') && !key.contains('('))
            return false;
        std::vector<std::byte> message;
        const decode_result read = append_the_items_of_the_text(message, key);
        if (read.ec != errc{}) [[unlikely]] {
            fault = {place_of(key) + read.offset, read.ec};
            return std::nullopt;
        }
        const std::span<const std::byte> encoded{message};
        no_report report;
        key_of_a_pair<std::byte> found;
        std::ignore = read_the_key(start_at(encoded), found, encoded, report);
        return step.is_a_name ? is_selected(found, name_in(path, step))
                              : index.is_in_range && is_the_integer(found.found, index.index);
    }

    bool opens(std::string_view token, char closing) noexcept
    {
        if (count_of_open_brackets == closings.size()) [[unlikely]]
            return fails_at(text.remaining(), errc::nested_too_deep);
        if (!text.takes(token)) [[unlikely]]
            return fails_here();
        std::span{closings}.subspan(count_of_open_brackets).front() = closing;
        ++count_of_open_brackets;
        return true;
    }

    bool closes(std::string_view token) noexcept
    {
        if (std::span{closings}.first(count_of_open_brackets).back() != token.front() || !text.takes(token))
            [[unlikely]]
            return fails_here();
        --count_of_open_brackets;
        return true;
    }

    bool takes_an_item() noexcept
    {
        const std::string_view text_at_its_start = text.remaining();
        count_of_open_brackets = 0;
        while (goes_on_in_the_item())
            if (!takes_a_token()) [[unlikely]]
                return false;
        if ((text.is_at_the_end() && count_of_open_brackets != 0) ||
            text.remaining().size() == text_at_its_start.size()) [[unlikely]]
            return fails_here();
        item = std::string_view{text_at_its_start.begin(), text.remaining().begin()};
        return true;
    }

    bool goes_on_in_the_item() const noexcept
    {
        if (text.is_at_the_end())
            return false;
        const char c = text.remaining().front();
        return count_of_open_brackets != 0 ||
               !(characters_between_two_items.contains(c) || std::string_view{"]})>#/"}.contains(c));
    }

    bool takes_a_token() noexcept
    {
        const char first = text.remaining().front();
        switch (first) {
        case '"':
        case '\'':
            return takes_a_string();
        case '`':
            return takes_a_raw_string();
        case '[':
            return opens("[", ']');
        case '{':
            return opens("{", '}');
        case '(':
            return opens("(", ')');
        case '<':
            return opens("<<", '>');
        case ']':
            return closes("]");
        case '}':
            return closes("}");
        case ')':
            return closes(")");
        case '>':
            return closes(">>");
        case '#':
        case '/':
            return takes_the_blank_space();
        default:
            text.take_while([&places = count_of_open_brackets == 0 ? inside_an_item : inside_a_container](
                                char c) { return holds_for(places, c); });
            return true;
        }
    }

    bool takes_a_string() noexcept
    {
        const char quote = text.take(1).front();
        for (;;) {
            const std::string_view rest = text.remaining();
            const std::size_t place = rest.find(quote);
            if (place == std::string_view::npos) [[unlikely]] {
                text.take(rest.size());
                return fails_here();
            }
            const std::string_view content = text.take(place);
            const std::size_t behind_the_last_other = content.find_last_not_of('\\') + 1;
            const bool is_escaped = (content.size() - behind_the_last_other) % 2 != 0;
            text.take(1);
            if (!is_escaped)
                return true;
        }
    }

    bool takes_a_raw_string() noexcept
    {
        const auto is_a_backquote = [](char c) { return c == '`'; };
        const std::string_view text_at_its_start = text.remaining();
        const std::size_t width = text.take_while(is_a_backquote).size();
        for (std::size_t width_here = 0; width_here != width;) {
            text.take_while([](char c) { return c != '`'; });
            if (text.is_at_the_end()) [[unlikely]]
                return fails_here();
            width_here = text.take_while(is_a_backquote).size();
            if (width_here > width) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
        }
        return true;
    }

    std::string_view whole;
    characters_of_the_notation text;
    std::string_view item;
    decode_result fault{0, errc{}};
    std::size_t count_of_open_brackets = 0;
    std::array<char, greatest_depth_that_can_be_read> closings{};
    bool stands_at_an_item_with_no_elements = false;
};

item_at_a_path item_of_the_text_at(std::string_view text, std::string_view path,
                                   std::span<const segment> segments,
                                   std::span<const path_argument> arguments)
{
    return walk_over_the_notation{text}.read(path, segments, arguments);
}

first_item_of_a_text first_item_of(std::string_view text)
{
    return walk_over_the_notation{text}.read_the_first();
}

template <byte_of_a_message B>
decode_result replace_by_the_first_item_of(std::vector<B> &message, data_item<B> &item, std::string_view text)
{
    if (the_two_overlap(text, view_as<char>(std::span<const B>{message}))) [[unlikely]]
        throw_invalid_argument("cbor: parse does not read a text that stands in the message it replaces");
    item = data_item<B>{};
    message.clear();
    const auto [found, start_of_the_next] = first_item_of(text);
    if (found.result.ec != errc{}) [[unlikely]]
        return found.result;
    const decode_result read = append_the_items_of_the_text(message, found.item);
    if (read.ec != errc{}) [[unlikely]]
        return error_of_the_text(text, {found.result.offset + read.offset, read.ec});
    fills_a_data_item::with(item, std::span<const B>{message});
    return {start_of_the_next, errc{}};
}
template decode_result replace_by_the_first_item_of(std::vector<std::byte> &, data_item<std::byte> &,
                                                    std::string_view);
template decode_result replace_by_the_first_item_of(std::vector<char> &, data_item<char> &, std::string_view);

} // namespace cbor::detail::edn
