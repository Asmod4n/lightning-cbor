// The heads and the contents of the data items that a text in JSON or in the diagnostic notation of CBOR
// (EDN) writes down (RFC 8949, sections 3 and 8). The reads of read.hpp take them as they take the heads of a
// message, and no message is made. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29
#ifndef CBOR_DETAIL_HEADS_OF_A_TEXT_HPP
#define CBOR_DETAIL_HEADS_OF_A_TEXT_HPP

#include "access.hpp"
#include "characters_to_read.hpp"
#include "head.hpp"
#include "skip.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace cbor::detail
{

namespace edn
{

inline constexpr std::size_t greatest_count_of_open_containers = 128;

constexpr bool is_a_character_of_the_blank_space(std::uint8_t octet) noexcept
{
    return (static_cast<unsigned>(octet == to_uint8(' ')) | static_cast<unsigned>(octet == to_uint8('\n')) |
            static_cast<unsigned>(octet == to_uint8('\r')) |
            static_cast<unsigned>(octet == to_uint8('\t'))) != 0;
}

constexpr std::string_view behind_the_first(std::size_t count, std::string_view text) noexcept
{
    std::string_view rest = text;
    rest.remove_prefix(count);
    return rest;
}

[[gnu::always_inline]] constexpr std::string_view
behind_the_run_of_blank_characters_of(std::string_view text) noexcept
{
    std::string_view rest = text;
    while (!rest.empty() && is_a_character_of_the_blank_space(to_uint8(rest.front())))
        rest.remove_prefix(1);
    return rest;
}

[[gnu::always_inline]] constexpr std::string_view
behind_the_blank_characters_of(std::string_view text) noexcept
{
    if (text.empty() || to_uint8(text.front()) > to_uint8(' '))
        return text;
    const std::string_view rest = behind_the_first(1, text);
    if (text.front() == ' ' && (rest.empty() || to_uint8(rest.front()) > to_uint8(' ')))
        return rest;
    return behind_the_run_of_blank_characters_of(text);
}

std::string_view behind_the_comments_of(std::string_view text) noexcept;

[[gnu::always_inline]] constexpr std::string_view behind_the_blank_space_of(std::string_view text) noexcept
{
    const std::string_view rest = behind_the_blank_characters_of(text);
    if (rest.starts_with('/') || rest.starts_with('#')) [[unlikely]]
        return behind_the_comments_of(rest);
    return rest;
}

inline constexpr std::size_t greatest_count_of_heads_in_one_literal = 4;
struct heads_of_an_item {
    std::array<head, greatest_count_of_heads_in_one_literal> heads{};
    std::size_t count = 0;
};

struct item_of_a_text {
    std::size_t size_of_the_text = 0;
    std::size_t size_of_the_rest = 0;
    heads_of_an_item heads{};
    std::span<const char> content{};
    std::optional<std::size_t> size_of_the_text_inside{};
};

struct container_of_a_text {
    std::size_t size_of_the_text = 0;
    std::size_t size_of_the_rest = 0;
    std::uint64_t argument = 0;
    major_type major{};
};
using containers_of_a_text = std::vector<container_of_a_text>;

struct place_of_an_item {
    std::size_t start;
    std::size_t start_of_the_next;
};
struct first_place_of_a_text {
    std::optional<place_of_an_item> place{};
    containers_of_a_text containers{};
};
struct result_of_a_text {
    decode_result result;
    containers_of_a_text containers{};
};
first_place_of_a_text place_of_the_first_item_of(std::string_view text);
result_of_a_text result_of_the_notation(std::string_view text);

struct memory_of_a_read {
    std::string_view text;
    std::optional<containers_of_a_text> containers_of_a_valid_text{};
    std::size_t count_of_open_containers = 0;
    std::vector<char> room_for_a_string{};
    std::optional<item_of_a_text> item{};
};

std::optional<item_of_a_text> item_at_the_start_of(std::string_view text, std::size_t containers_around_it,
                                                   memory_of_a_read &memory);

} // namespace edn

class CBOR_VIEW items_of_a_text
{
    edn::memory_of_a_read *memory = nullptr;
    std::size_t count_of_places = 0;

  public:
    constexpr items_of_a_text() noexcept = default;
    constexpr explicit items_of_a_text(edn::memory_of_a_read &of_the_read) noexcept
        : memory{&of_the_read}, count_of_places{of_the_read.text.size()}
    {
    }
    constexpr std::size_t size() const noexcept { return count_of_places; }
    constexpr items_of_a_text subspan(std::size_t place) const noexcept
    {
        items_of_a_text behind = *this;
        behind.count_of_places -= place;
        return behind;
    }
    constexpr edn::memory_of_a_read *memory_of_the_read() const noexcept { return memory; }
};

class [[nodiscard]] CBOR_VIEW cursor_of_the_heads_of_a_text
{
    edn::memory_of_a_read *memory = nullptr;
    std::size_t size_of_the_text = 0;
    std::size_t count_of_read_heads = 0;
    std::size_t count_of_entered_containers = 0;

    std::string_view text_from_here() const noexcept
    {
        return std::string_view{std::span<const char>{memory->text}.last(size_of_the_text)};
    }
    const edn::item_of_a_text *item_in_the_memory() const noexcept
    {
        if (memory == nullptr || !memory->item || memory->item->size_of_the_text != size_of_the_text)
            return nullptr;
        return &*memory->item;
    }

  public:
    using whole = items_of_a_text;
    using octet = char;
    static constexpr bool gives_the_head_of_each_item = true;

    constexpr cursor_of_the_heads_of_a_text() noexcept = default;
    explicit cursor_of_the_heads_of_a_text(items_of_a_text items) noexcept
        : memory{items.memory_of_the_read()}, size_of_the_text{items.size()}
    {
        if (memory == nullptr || !memory->item || memory->item->heads.count == 1)
            return;
        const edn::item_of_a_text &item = *memory->item;
        if (size_of_the_text < item.size_of_the_text && size_of_the_text > item.size_of_the_rest) {
            count_of_read_heads = item.size_of_the_text - size_of_the_text;
            size_of_the_text = item.size_of_the_text;
        }
    }
    constexpr explicit operator bool() const noexcept { return memory != nullptr; }
    constexpr std::size_t count_of_places_left() const noexcept
    {
        return size_of_the_text - count_of_read_heads;
    }
    constexpr bool is_behind_a_whole_item() const noexcept
    {
        return memory != nullptr && count_of_read_heads == 0 && count_of_entered_containers == 0;
    }

    const edn::item_of_a_text *item() const
    {
        if (memory == nullptr || size_of_the_text == 0) [[unlikely]]
            return nullptr;
        if (const edn::item_of_a_text *const read_before = item_in_the_memory())
            return read_before;
        memory->item.reset();
        memory->item = edn::item_at_the_start_of(
            text_from_here(), memory->count_of_open_containers + count_of_entered_containers, *memory);
        return item_in_the_memory();
    }
    std::span<const char> remaining_bytes() const noexcept
    {
        const edn::item_of_a_text *const here = item_in_the_memory();
        return here == nullptr ? std::span<const char>{} : here->content;
    }
    std::optional<head> next_head() const
    {
        const edn::item_of_a_text *const here = item();
        if (here == nullptr || count_of_read_heads >= here->heads.count) [[unlikely]]
            return std::nullopt;
        return element_at(here->heads.heads, count_of_read_heads);
    }
    bool reads_the_next_head(head &found) const
    {
        const std::optional<head> next = next_head();
        found = next.value_or(head{});
        return next.has_value();
    }

    cursor_of_the_heads_of_a_text behind_the_item() const noexcept
    {
        const edn::item_of_a_text *const here = item_in_the_memory();
        if (here == nullptr) [[unlikely]]
            return {};
        cursor_of_the_heads_of_a_text next = *this;
        next.count_of_read_heads = 0;
        next.size_of_the_text = here->size_of_the_rest;
        next.goes_to_the_next_item();
        return next;
    }
    cursor_of_the_heads_of_a_text behind_the_head(const head &read) const noexcept
    {
        const edn::item_of_a_text *const here = item_in_the_memory();
        if (here == nullptr) [[unlikely]]
            return {};
        cursor_of_the_heads_of_a_text next = *this;
        if (here->size_of_the_text_inside) {
            next.size_of_the_text = *here->size_of_the_text_inside;
            ++next.count_of_entered_containers;
            if (read.major != major_type::tag && read.argument == 0)
                next.goes_to_the_next_item();
            return next;
        }
        ++next.count_of_read_heads;
        const bool has_a_content =
            read.major == major_type::byte_string || read.major == major_type::text_string;
        return next.count_of_read_heads == here->heads.count && !has_a_content ? behind_the_item() : next;
    }
    cursor_of_the_heads_of_a_text behind_one_item() const
    {
        const edn::item_of_a_text *const here = item();
        const std::optional<head> next = next_head();
        if (here == nullptr || !next) [[unlikely]]
            return {};
        const bool is_one_head_of_several =
            next->major == major_type::unsigned_integer && count_of_read_heads + 1 < here->heads.count;
        return is_one_head_of_several ? behind_the_head(*next) : behind_the_item();
    }

  private:
    void goes_to_the_next_item() noexcept
    {
        std::string_view rest = text_from_here();
        while (count_of_entered_containers != 0) {
            rest = edn::behind_the_blank_space_of(rest);
            if (rest.starts_with(',') || rest.starts_with(':'))
                rest = edn::behind_the_blank_space_of(edn::behind_the_first(1, rest));
            if (!rest.starts_with(']') && !rest.starts_with('}') && !rest.starts_with(')'))
                break;
            rest = edn::behind_the_first(1, rest);
            --count_of_entered_containers;
        }
        size_of_the_text = rest.size();
    }
};

class CBOR_VIEW content_and_rest_of_a_text
{
    std::span<const char> characters{};
    cursor_of_the_heads_of_a_text next{};

  public:
    constexpr content_and_rest_of_a_text() noexcept = default;
    constexpr content_and_rest_of_a_text(std::span<const char> first,
                                         cursor_of_the_heads_of_a_text after) noexcept
        : characters{first}, next{after}
    {
    }
    constexpr std::span<const char> front() const noexcept { return characters; }
    constexpr cursor_of_the_heads_of_a_text rest() const noexcept { return next; }
};

inline cursor_of_the_heads_of_a_text start_at(items_of_a_text items) noexcept
{
    return cursor_of_the_heads_of_a_text{items};
}

constexpr std::size_t place_in(items_of_a_text items, cursor_of_the_heads_of_a_text at) noexcept
{
    return items.size() - at.count_of_places_left();
}

inline cursor_of_the_heads_of_a_text read_head(cursor_of_the_heads_of_a_text at, head &found)
{
    if (!at.reads_the_next_head(found)) [[unlikely]]
        return {};
    return at.behind_the_head(found);
}

inline content_and_rest_of_a_text split_at(cursor_of_the_heads_of_a_text at, std::uint64_t count) noexcept
{
    const std::span<const char> content = at.remaining_bytes();
    if (!at || content.size() != count) [[unlikely]]
        return {};
    return {content, at.behind_the_item()};
}

inline bool is_at_null(cursor_of_the_heads_of_a_text at)
{
    head found{};
    return at.reads_the_next_head(found) && found.major == major_type::simple_or_float &&
           found.information == rfc8949::information_of_null;
}

constexpr bool the_count_is_more_than_the_rest_holds(std::uint64_t, std::uint64_t,
                                                     cursor_of_the_heads_of_a_text) noexcept
{
    return false;
}

inline decode_result find_the_error_of_the_head(items_of_a_text items)
{
    head found{};
    if (items.size() == 0) [[unlikely]]
        return {0, errc::unexpected_end};
    return {0, start_at(items).reads_the_next_head(found) ? errc{} : errc::not_well_formed};
}

template <class Report>
cursor_of_the_heads_of_a_text skip_data_items(cursor_of_the_heads_of_a_text at, std::uint64_t count,
                                              items_of_a_text items, Report &report)
{
    for (std::uint64_t skipped = 0; skipped < count; ++skipped) {
        const std::size_t place = place_in(items, at);
        at = at.behind_one_item();
        if (!at) [[unlikely]] {
            report(errc::not_well_formed, place);
            return {};
        }
    }
    return at;
}

} // namespace cbor::detail

#endif
