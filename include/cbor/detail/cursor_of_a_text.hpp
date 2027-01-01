// The cursor over a text in JSON or in the diagnostic notation of CBOR (EDN). It gives the heads, the strings
// and the separators of the items to the reads of read.hpp, so a value is filled by the same code as from a
// message. An item that JSON does not have is read over its heads, see heads_of_a_text.hpp.
// https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29#section-5.1
#ifndef CBOR_DETAIL_CURSOR_OF_A_TEXT_HPP
#define CBOR_DETAIL_CURSOR_OF_A_TEXT_HPP

#include "characters_to_read.hpp"
#include "heads_of_a_text.hpp"
#include "structure.hpp"
#include "variant.hpp"

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
{

namespace edn
{

struct string_at_the_start {
    std::size_t size_of_the_content = 0;
    bool is_read = false;
};

std::string_view behind_a_usual_scalar(std::string_view text, head &found) noexcept;
string_at_the_start string_at_the_start_of(std::string_view text) noexcept;

struct string_with_escapes {
    std::span<const char> content{};
    std::string_view rest{};
    bool is_read = false;
};
string_with_escapes string_with_escapes_at_the_start_of(std::string_view text, std::vector<char> &room);

} // namespace edn

class [[nodiscard]] CBOR_VIEW cursor_of_a_text
{
    edn::memory_of_a_read *memory = nullptr;
    std::size_t size_of_the_rest = 0;

  public:
    using whole = std::string_view;
    struct count_of_items {
        char closing_bracket = ']';
        bool is_before_the_first = true;
    };

    constexpr cursor_of_a_text() noexcept = default;
    constexpr explicit cursor_of_a_text(edn::memory_of_a_read &of_the_read) noexcept
        : memory{&of_the_read}, size_of_the_rest{of_the_read.text.size()}
    {
    }
    constexpr explicit operator bool() const noexcept { return memory != nullptr; }
    [[gnu::always_inline]] constexpr std::string_view remaining() const noexcept
    {
        if (memory == nullptr) [[unlikely]]
            return {};
        return std::string_view{std::span<const char>{memory->text}.last(size_of_the_rest)};
    }
    constexpr edn::memory_of_a_read &memory_of_the_read() const noexcept { return *memory; }
    [[gnu::always_inline]] constexpr cursor_of_a_text moved_to(std::string_view rest) const noexcept
    {
        cursor_of_a_text moved;
        moved.memory = rest.data() == nullptr ? nullptr : memory;
        moved.size_of_the_rest = rest.size();
        return moved;
    }
    [[gnu::always_inline]] constexpr cursor_of_a_text behind_the_blank_space() const noexcept
    {
        return moved_to(edn::behind_the_blank_space_of(remaining()));
    }
};

class CBOR_VIEW string_and_rest
{
    std::span<const char> characters{};
    cursor_of_a_text next{};

  public:
    constexpr string_and_rest() noexcept = default;
    constexpr string_and_rest(std::span<const char> first, cursor_of_a_text after) noexcept
        : characters{first}, next{after}
    {
    }
    constexpr std::span<const char> front() const noexcept { return characters; }
    constexpr cursor_of_a_text rest() const noexcept { return next; }
};

constexpr std::size_t place_in(std::string_view whole, cursor_of_a_text at) noexcept
{
    return whole.size() - at.remaining().size();
}

inline cursor_of_the_heads_of_a_text heads_from(cursor_of_a_text at) noexcept
{
    if (!at) [[unlikely]]
        return {};
    edn::memory_of_a_read &memory = at.memory_of_the_read();
    return start_at(items_of_a_text{memory}.subspan(place_in(memory.text, at)));
}
inline cursor_of_a_text behind_the_heads(cursor_of_a_text at, cursor_of_the_heads_of_a_text end) noexcept
{
    if (!end.is_behind_a_whole_item()) [[unlikely]]
        return {};
    const std::span<const char> text{at.remaining()};
    return at.moved_to(std::string_view{text.last(end.count_of_places_left())});
}

CBOR_NOINLINE inline cursor_of_a_text read_head_over_the_heads(cursor_of_a_text at, head &found)
{
    return behind_the_heads(at, read_head(heads_from(at), found));
}
inline cursor_of_a_text read_head(cursor_of_a_text at, head &found)
{
    const std::string_view rest = edn::behind_a_usual_scalar(at.remaining(), found);
    if (rest.data() != nullptr) [[likely]]
        return at.moved_to(rest);
    return read_head_over_the_heads(at, found);
}

constexpr bool is_at_null(cursor_of_a_text at) noexcept
{
    return at.remaining().starts_with("null");
}

[[gnu::always_inline]] constexpr cursor_of_a_text open_the_container(cursor_of_a_text at,
                                                                     char bracket) noexcept
{
    if (!at.remaining().starts_with(bracket) || at.memory_of_the_read().count_of_open_containers ==
                                                    edn::greatest_count_of_open_containers) [[unlikely]]
        return {};
    ++at.memory_of_the_read().count_of_open_containers;
    return at.moved_to(edn::behind_the_first(1, at.remaining())).behind_the_blank_space();
}
[[gnu::always_inline]] constexpr cursor_of_a_text close_the_container(cursor_of_a_text at,
                                                                      char bracket) noexcept
{
    if (!at.remaining().starts_with(bracket)) [[unlikely]]
        return {};
    --at.memory_of_the_read().count_of_open_containers;
    return at.moved_to(edn::behind_the_first(1, at.remaining()));
}

[[gnu::always_inline]] constexpr cursor_of_a_text behind_a_separator(cursor_of_a_text at) noexcept
{
    const cursor_of_a_text behind_the_blank = at.behind_the_blank_space();
    if (behind_the_blank.remaining().starts_with(',')) [[likely]]
        return at.moved_to(edn::behind_the_first(1, behind_the_blank.remaining())).behind_the_blank_space();
    return behind_the_blank;
}

[[gnu::always_inline]] constexpr bool goes_to_another_item(cursor_of_a_text &at,
                                                           cursor_of_a_text::count_of_items &count) noexcept
{
    const std::size_t size_before = at.remaining().size();
    if (!count.is_before_the_first)
        at = behind_a_separator(at);
    if (at.remaining().starts_with(count.closing_bracket)) {
        at = close_the_container(at, count.closing_bracket);
        return false;
    }
    if (!count.is_before_the_first && at.remaining().size() == size_before) [[unlikely]]
        at = {};
    count.is_before_the_first = false;
    return bool{at};
}
constexpr cursor_of_a_text behind_the_separator_before(std::size_t index, cursor_of_a_text at) noexcept
{
    if (index == 0)
        return at;
    const cursor_of_a_text next = behind_a_separator(at);
    if (next.remaining().size() == at.remaining().size()) [[unlikely]]
        return {};
    return next;
}
constexpr cursor_of_a_text behind_the_end_of_an_array_of(std::size_t count_of_elements,
                                                         cursor_of_a_text at) noexcept
{
    const bool can_have_a_separator = count_of_elements != 0 && !at.remaining().starts_with(']');
    return close_the_container(can_have_a_separator ? behind_a_separator(at) : at, ']');
}
[[gnu::always_inline]] constexpr cursor_of_a_text behind_the_separator_of_a_key(cursor_of_a_text at) noexcept
{
    const cursor_of_a_text at_the_colon = at.behind_the_blank_space();
    if (!at_the_colon.remaining().starts_with(':')) [[unlikely]]
        return {};
    return at.moved_to(edn::behind_the_first(1, at_the_colon.remaining())).behind_the_blank_space();
}

CBOR_NOINLINE inline string_and_rest read_the_content_over_the_heads(cursor_of_a_text at, major_type major)
{
    if (at && major == major_type::text_string) {
        edn::memory_of_a_read &memory = at.memory_of_the_read();
        memory.item.reset();
        const edn::string_with_escapes found =
            edn::string_with_escapes_at_the_start_of(at.remaining(), memory.room_for_a_string);
        if (found.is_read) [[likely]]
            return {found.content, at.moved_to(found.rest)};
    }
    const content_and_rest_of_a_text content = read_the_content_of_a_string(heads_from(at), major);
    return {content.front(), behind_the_heads(at, content.rest())};
}
[[gnu::always_inline]] inline string_and_rest read_the_content_of_a_string(cursor_of_a_text at,
                                                                           major_type major)
{
    if (major == major_type::text_string) {
        const std::string_view text = at.remaining();
        const edn::string_at_the_start found = edn::string_at_the_start_of(text);
        if (found.is_read) [[likely]] {
            const std::string_view content_and_rest = edn::behind_the_first(1, text);
            return {std::span<const char>{content_and_rest}.first(found.size_of_the_content),
                    at.moved_to(edn::behind_the_first(found.size_of_the_content + 1, content_and_rest))};
        }
    }
    return read_the_content_over_the_heads(at, major);
}
[[gnu::always_inline]] inline string_and_rest read_the_name_of_a_member(cursor_of_a_text at)
{
    const string_and_rest key = read_the_content_of_a_string(at, major_type::text_string);
    if (!key.rest()) [[unlikely]]
        return {};
    return {key.front(), behind_the_separator_of_a_key(key.rest())};
}

struct tag_at_the_start {
    std::uint64_t number = 0;
    std::size_t size_of_the_text_at_the_bracket = 0;
    bool is_read = false;
};
constexpr tag_at_the_start tag_at_the_start_of(std::string_view text) noexcept
{
    if (text.empty() || !is_a_decimal_digit(text.front()))
        return {};
    characters_to_read behind{text};
    const std::optional<std::uint64_t> number = behind.take_the_number_without_leading_zeros<std::uint64_t>();
    return {number.value_or(0), behind.remaining().size(), number.has_value() && behind.is_at('(')};
}

enum class form_of_a_tagged_item : std::uint8_t { is_the_content, has_the_tag_before_a_bracket, is_another };
constexpr form_of_a_tagged_item form_of_the_item_at(cursor_of_a_text at, tag_of_the_type tag) noexcept
{
    if (tag.requirement == tag_requirement::not_a_tag)
        return form_of_a_tagged_item::is_the_content;
    const tag_at_the_start found = tag_at_the_start_of(at.remaining());
    if (found.is_read && found.number == tag.number)
        return form_of_a_tagged_item::has_the_tag_before_a_bracket;
    return tag.requirement == tag_requirement::optional_tag && !found.is_read
               ? form_of_a_tagged_item::is_the_content
               : form_of_a_tagged_item::is_another;
}

template <class Read, class ReadOverTheHeads>
cursor_of_a_text read_an_item_with_a_tag(cursor_of_a_text at, tag_of_the_type tag, Read read_the_content,
                                         ReadOverTheHeads read_over_the_heads)
{
    switch (form_of_the_item_at(at, tag)) {
    case form_of_a_tagged_item::is_the_content:
        return read_the_content(at);
    case form_of_a_tagged_item::has_the_tag_before_a_bracket: {
        const std::span<const char> text{at.remaining()};
        const cursor_of_a_text at_the_bracket = at.moved_to(
            std::string_view{text.last(tag_at_the_start_of(at.remaining()).size_of_the_text_at_the_bracket)});
        const cursor_of_a_text end = read_the_content(open_the_container(at_the_bracket, '('));
        return close_the_container(end.behind_the_blank_space(), ')');
    }
    case form_of_a_tagged_item::is_another:
        break;
    }
    return behind_the_heads(at, read_over_the_heads(heads_from(at)));
}

inline cursor_of_a_text skip_an_item_that_is_no_container(cursor_of_a_text at)
{
    const std::string_view text = at.remaining();
    const edn::string_at_the_start string = edn::string_at_the_start_of(text);
    if (string.is_read)
        return at.moved_to(edn::behind_the_first(string.size_of_the_content + 2, text));
    head found{};
    const std::string_view rest = edn::behind_a_usual_scalar(text, found);
    if (rest.data() != nullptr) [[likely]]
        return at.moved_to(rest);
    return behind_the_heads(at, heads_from(at).behind_one_item());
}

inline cursor_of_a_text skip_an_item_of_json(cursor_of_a_text at)
{
    std::bitset<edn::greatest_count_of_open_containers> is_a_map;
    std::size_t depth = 0;
    const auto items_of_the_innermost = [&](bool is_before_the_first) {
        return cursor_of_a_text::count_of_items{.closing_bracket = is_a_map.test(depth - 1) ? '}' : ']',
                                                .is_before_the_first = is_before_the_first};
    };
    for (cursor_of_a_text next = at;;) {
        const bool opens_a_map = next.remaining().starts_with('{');
        const bool opens = opens_a_map || next.remaining().starts_with('[');
        next = opens ? open_the_container(next, opens_a_map ? '{' : '[')
                     : skip_an_item_that_is_no_container(next);
        if (!next) [[unlikely]]
            return {};
        if (opens) {
            is_a_map.set(depth, opens_a_map);
            ++depth;
        } else if (depth == 0) {
            return next;
        }
        cursor_of_a_text::count_of_items count = items_of_the_innermost(opens);
        while (!goes_to_another_item(next, count)) {
            if (!next) [[unlikely]]
                return {};
            --depth;
            if (depth == 0)
                return next;
            count = items_of_the_innermost(false);
        }
        if (is_a_map.test(depth - 1))
            next = read_the_name_of_a_member(next).rest();
    }
}

template <class Report>
cursor_of_a_text skip_data_items(cursor_of_a_text at, std::uint64_t, std::string_view, Report &)
{
    static_assert(!Report::is_wanted);
    const std::size_t open_before = at.memory_of_the_read().count_of_open_containers;
    const cursor_of_a_text next = skip_an_item_of_json(at);
    if (next) [[likely]]
        return next;
    at.memory_of_the_read().count_of_open_containers = open_before;
    return behind_the_heads(at, heads_from(at).behind_one_item());
}

inline std::optional<std::uint64_t> count_of_the_items_inside(cursor_of_a_text at)
{
    const bool is_a_map = at.remaining().starts_with('{');
    const std::size_t open_before = at.memory_of_the_read().count_of_open_containers;
    cursor_of_a_text::count_of_items items{.closing_bracket = is_a_map ? '}' : ']'};
    cursor_of_a_text next = open_the_container(at, is_a_map ? '{' : '[');
    std::uint64_t count = 0;
    while (next && goes_to_another_item(next, items)) {
        next = skip_an_item_of_json(is_a_map ? read_the_name_of_a_member(next).rest() : next);
        ++count;
    }
    at.memory_of_the_read().count_of_open_containers = open_before;
    return next ? std::optional{count} : std::nullopt;
}

template <class T> consteval bool is_read_over_its_heads() noexcept
{
    return !(scalar<T> || enumeration<T> || structure<T> || character<T> || string<T> || optional_item<T> ||
             array_of_items<T> || typed_array_that_is_read<T> || tuple_of_items<T> || set<T> || map<T> ||
             is_a_tagged_item<T> || is_a_variant<T>);
}

template <class T> cursor_of_a_text read_over_its_heads(cursor_of_a_text at, T &value)
{
    const cursor_of_the_heads_of_a_text heads = heads_from(at);
    if (is_at_null(heads) && !is_at_null(at)) [[unlikely]]
        return {};
    return behind_the_heads(at, read(heads, value));
}

template <class T>
    requires(is_read_over_its_heads<T>())
cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    return read_over_its_heads(at, value);
}

template <class T, tag_of_the_type Tag>
cursor_of_a_text read(cursor_of_a_text at, basic_tagged_item<T, Tag> &value)
{
    return read_an_item_with_a_tag(
        at, Tag, [&value](cursor_of_a_text content) { return read(content, value.content); },
        [&value](cursor_of_the_heads_of_a_text heads) { return read(heads, value); });
}

template <class T>
    requires enumeration_that_names_a_tag<T>
cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    std::underlying_type_t<T> number{};
    const cursor_of_a_text next = read_an_item_with_a_tag(
        at, tag_of_the_enumeration<T>(),
        [&number](cursor_of_a_text content) { return read(content, number); },
        [&number](cursor_of_the_heads_of_a_text heads) {
            return read(read_the_tag(heads, tag_of_the_enumeration<T>()), number);
        });
    if (!next) [[unlikely]]
        return {};
    value = T{number};
    return next;
}

template <structure T, class Report>
cursor_of_a_text read_structure(cursor_of_a_text at, T &value, std::string_view encoded, Report &report)
{
    if constexpr (struct_that_names_a_tag<T>)
        return read_an_item_with_a_tag(
            at, tag_of_the_struct<T>(),
            [&](cursor_of_a_text content) {
                return read_the_content_of_a_structure(content, value, encoded, report);
            },
            [&value](cursor_of_the_heads_of_a_text heads) { return read(heads, value); });
    else
        return read_the_content_of_a_structure(at, value, encoded, report);
}

template <tag_of_the_type Entry, class M, class Report>
cursor_of_a_text read_the_item_with_the_tag_of_its_entry(cursor_of_a_text at, M &place,
                                                         std::string_view encoded, Report &report)
{
    if constexpr (Entry.requirement == tag_requirement::not_a_tag)
        return read_the_content_without_its_tag(at, place, encoded, report);
    else
        return read_an_item_with_a_tag(
            at, Entry, [&place](cursor_of_a_text content) { return read(content, place); },
            [&](cursor_of_the_heads_of_a_text heads) {
                return read_the_item_with_the_tag_of_its_entry<Entry>(heads, place, items_of_a_text{},
                                                                      report);
            });
}

template <class... Ts> consteval bool an_alternative_takes_one_count_of_elements()
{
    std::vector<std::uint64_t> counts;
    (add_the_numbers_that_the_alternative_names<Ts>(counts), ...);
    const auto array_of = [](std::uint64_t count) {
        return head{.major = major_type::array, .information = 0, .argument = count};
    };
    const auto takes_it_and_no_other = [&]<class T>(std::type_identity<T>, std::uint64_t count) {
        return the_alternative_takes<T, true>(array_of(count)) &&
               !the_alternative_takes<T, true>(array_of(std::numeric_limits<std::uint64_t>::max()));
    };
    return std::ranges::any_of(counts, [&](std::uint64_t count) {
        return (takes_it_and_no_other(std::type_identity<Ts>{}, count) || ...);
    });
}

template <bool count_is_needed> std::optional<head> head_of_the_item(cursor_of_a_text at)
{
    const std::string_view text = at.remaining();
    head found{};
    if (edn::behind_a_usual_scalar(text, found).data() != nullptr)
        return found;
    if (const edn::string_at_the_start string = edn::string_at_the_start_of(text); string.is_read)
        return head{
            .major = major_type::text_string, .information = 0, .argument = string.size_of_the_content};
    if (const tag_at_the_start tag = tag_at_the_start_of(text); tag.is_read)
        return head{.major = major_type::tag, .information = 0, .argument = tag.number};
    if (text.starts_with('{') || text.starts_with('[')) {
        const std::optional<std::uint64_t> count =
            count_is_needed ? count_of_the_items_inside(at) : std::optional<std::uint64_t>{0};
        if (count)
            return head{.major = text.starts_with('{') ? major_type::map : major_type::array,
                        .information = 0,
                        .argument = *count};
    }
    return heads_from(at).next_head();
}

template <class... Ts>
    requires stands_for_a_data_item<std::variant<Ts...>>
cursor_of_a_text read(cursor_of_a_text at, std::variant<Ts...> &value)
{
    static_assert(the_head_selects_the_alternative<Ts...>);
    const std::optional<head> found =
        head_of_the_item<an_alternative_takes_one_count_of_elements<Ts...>()>(at);
    if (!found || (takes<std::nullptr_t>(*found) && !is_at_null(at))) [[unlikely]]
        return {};
    const std::size_t selected = index_of_the_alternative_that_takes<Ts...>(*found);
    if (selected == sizeof...(Ts)) [[unlikely]]
        return {};
    cursor_of_a_text next;
    call_at_the_index(
        selected, std::index_sequence_for<Ts...>{},
        [&]<std::size_t I>(std::in_place_index_t<I>) { next = read(at, alternative_to_fill<I>(value)); });
    return next;
}

template <class T>
    requires array_of_items<T> || typed_array_that_is_read<T>
cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    if (!at.remaining().starts_with('[')) [[unlikely]]
        return read_over_its_heads(at, value);
    if constexpr (is_a_vector<T> && container_with_a_state_in_its_allocator<T>) {
        const std::optional<std::uint64_t> count = count_of_the_items_inside(at);
        if (!count) [[unlikely]]
            return {};
        value.resize(saturating_cast<std::size_t>(*count));
    }
    cursor_of_a_text::count_of_items count;
    cursor_of_a_text next = open_the_container(at, '[');
    std::size_t count_of_read_elements = 0;
    if constexpr (is_a_deque_or_a_list<T>) {
        value.clear();
        while (goes_to_another_item(next, count)) {
            next = read_the_element_of(value, next, value.emplace_back());
            if (!next) [[unlikely]]
                return {};
        }
    } else if constexpr (is_a_std_array<T>) {
        for (auto &element : value) {
            next = read_the_element_of(value, behind_the_separator_before(count_of_read_elements, next),
                                       element);
            if (!next) [[unlikely]]
                return {};
            ++count_of_read_elements;
        }
        next = behind_the_end_of_an_array_of(count_of_read_elements, next);
    } else {
        while (goes_to_another_item(next, count)) {
            if (count_of_read_elements == value.size())
                value.emplace_back();
            next = read_the_element_of(value, next, element_at(value, count_of_read_elements));
            if (!next) [[unlikely]]
                return {};
            ++count_of_read_elements;
        }
        value.resize(count_of_read_elements);
    }
    return next;
}

template <string T> cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    const string_and_rest content = read_the_content_of_a_string(at, major_type_of<T>);
    if (!content.rest() || !set_the_string(value, content.front())) [[unlikely]]
        return {};
    return content.rest();
}

template <character T> cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    const string_and_rest content = read_the_content_of_a_string(at, major_type::text_string);
    if (!content.rest() || content.front().size() > most_octets_of_one<T> ||
        !set_the_character(value, content.front())) [[unlikely]]
        return {};
    return content.rest();
}

template <set T> cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    if (!at.remaining().starts_with('[')) [[unlikely]]
        return read_over_its_heads(at, value);
    cursor_of_a_text::count_of_items elements;
    cursor_of_a_text next = open_the_container(at, '[');
    value.clear();
    while (goes_to_another_item(next, elements)) {
        next = read_an_element_into_the_set(next, value);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <map T> cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    cursor_of_a_text::count_of_items pairs{.closing_bracket = '}'};
    cursor_of_a_text next = open_the_container(at, '{');
    value.clear();
    while (goes_to_another_item(next, pairs)) {
        auto key = value_with_the_allocator_of<typename T::key_type>(value);
        next = behind_the_separator_of_a_key(read(next, key));
        if (!next) [[unlikely]]
            return {};
        next = read_the_value_of_the_key(next, value, std::move(key));
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <std::size_t Count, class Read>
cursor_of_a_text read_each_element_of_an_array(cursor_of_a_text at, Read read_the_element)
{
    cursor_of_a_text next = open_the_container(at, '[');
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        std::ignore = ((next = read_the_element(std::in_place_index<I>, behind_the_separator_before(I, next)),
                        bool{next}) &&
                       ...);
    }(std::make_index_sequence<Count>{});
    return behind_the_end_of_an_array_of(Count, next);
}

template <tuple_of_items T> cursor_of_a_text read(cursor_of_a_text at, T &value)
{
    return read_each_element_of_an_array<std::tuple_size_v<T>>(
        at, [&value]<std::size_t I>(std::in_place_index_t<I>, cursor_of_a_text from) {
            return read(from, std::get<I>(value));
        });
}

template <structure T, class Report>
cursor_of_a_text read_the_array_of_a_structure(cursor_of_a_text at, T &value, std::string_view encoded,
                                               Report &report)
{
    return read_each_element_of_an_array<count_of_members<T>>(
        at, [&]<std::size_t I>(std::in_place_index_t<I>, cursor_of_a_text from) {
            return read_the_member<I>(from, value, encoded, report);
        });
}

template <structure T, class Report>
cursor_of_a_text read_the_map_of_a_structure(cursor_of_a_text at, T &value, std::string_view encoded,
                                             Report &report)
{
    static_assert(!Report::is_wanted);
    constexpr std::size_t count = count_of_members<T>;
    cursor_of_a_text::count_of_items pairs{.closing_bracket = '}'};
    cursor_of_a_text next = open_the_container(at, '{');
    members_that_were_seen<T> seen{};
    while (goes_to_another_item(next, pairs)) {
        const string_and_rest name = read_the_name_of_a_member(next);
        if (!name.rest()) [[unlikely]]
            return {};
        const std::size_t which = index_of_the_member<T>(name.front(), std::make_index_sequence<count>{});
        next = which == count
                   ? skip_data_items(name.rest(), 1, encoded, report)
                   : read_the_member_at_the_index(name.rest(), which, 0, value, seen, encoded, report);
        if (!next) [[unlikely]]
            return {};
    }
    if (!next || !complete_the_structure_or_report(value, seen, 0, report)) [[unlikely]]
        return {};
    return next;
}

namespace edn
{

enum class end_of_the_object : bool { is_after_the_read, can_be_during_the_read };

template <class T> consteval bool has_memory_outside_of_the_object()
{
    if constexpr (lists_its_members<T> || (std::ranges::range<T> && !is_a_std_array<T>)) {
        return true;
    } else {
        return holds_for_a_part_of<T>(
            []<class E>(std::type_identity<E>) { return has_memory_outside_of_the_object<E>(); });
    }
}

template <class T>
bool can_hold_the_text(const T &value, std::string_view text, end_of_the_object end) noexcept
{
    constexpr auto in_an_element = end_of_the_object::can_be_during_the_read;
    if (the_two_overlap(text, view_as<char>(std::as_bytes(std::span<const T>{std::addressof(value), 1}))))
        [[unlikely]]
        return true;
    if constexpr (!has_memory_outside_of_the_object<T>()) {
        return false;
    } else if constexpr (is_an_optional<T>) {
        return value.has_value() && can_hold_the_text(*value, text, in_an_element);
    } else if constexpr (is_a_tagged_item<T>) {
        return can_hold_the_text(value.content, text, end);
    } else if constexpr (is_a_variant<T>) {
        return [&value, text]<std::size_t... I>(std::index_sequence<I...>) {
            return ((std::get_if<I>(&value) != nullptr &&
                     can_hold_the_text(*std::get_if<I>(&value), text, in_an_element)) ||
                    ...);
        }(std::make_index_sequence<std::variant_size_v<T>>{});
    } else if constexpr (is_a_pair_or_a_tuple<T> || structure<T>) {
        if (lists_its_members<T> && end == in_an_element)
            return true;
        return [&value, text, end]<std::size_t... I>(std::index_sequence<I...>) {
            return (can_hold_the_text(member<I>(value), text, end) || ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (map<T> && std::ranges::input_range<const T>) {
        return std::ranges::any_of(value, [text](const auto &pair) {
            return can_hold_the_text(pair.first, text, in_an_element) ||
                   can_hold_the_text(pair.second, text, in_an_element);
        });
    } else if constexpr (map<T>) {
        return value.size() != 0;
    } else if constexpr (std::ranges::contiguous_range<const T> &&
                         !has_memory_outside_of_the_object<std::ranges::range_value_t<const T>>()) {
        return the_two_overlap(
            text, view_as<char>(std::as_bytes(std::span<const std::ranges::range_value_t<const T>>{value})));
    } else {
        return std::ranges::any_of(value, [text, end](const auto &element) {
            return can_hold_the_text(element, text, is_a_std_array<T> ? end : in_an_element);
        });
    }
}

template <class T, class Read>
decode_result read_a_text_that_is_not_in_the_value(std::string_view text, const T &value, Read read_from)
{
    if (can_hold_the_text(value, text, end_of_the_object::is_after_the_read)) [[unlikely]] {
        const std::string copy{text};
        return read_from(std::string_view{copy});
    }
    return read_from(text);
}

template <class T> std::string_view read_the_item_that_starts(std::string_view text, T &value)
{
    every_container_gets_an_allocator<T>();
    memory_of_a_read memory{.text = text};
    return read(cursor_of_a_text{memory}, value).remaining();
}

} // namespace edn

} // namespace cbor::detail

#endif
