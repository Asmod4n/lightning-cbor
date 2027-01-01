// The message of cbor::parse_edn. The grammar is section 5 of the draft, and each function names its rules in
// the order of the draft. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29#section-5
#include "edn_characters.hpp"
#include "edn_common.hpp"
#include "edn_decimal.hpp"
#include "edn_time.hpp"

#include <cbor/detail/bignum.hpp>
#include <cbor/detail/characters_to_read.hpp>
#include <cbor/detail/floating_point.hpp>
#include <cbor/detail/macros.hpp>
#include <cbor/detail/sink.hpp>
#include <cbor/detail/time_text.hpp>
#include <cbor/detail/utf8.hpp>
#include <cbor/edn.hpp>
#include <cbor/ip.hpp>
#include <cbor/parse_edn.hpp>
#if defined(WITH_GMP)
#include <cbor/gmp.hpp>
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace cbor
{

namespace detail::edn
{

inline constexpr int base_two = 2;
inline constexpr int base_eight = 8;
inline constexpr std::size_t hexadecimal_digits_of_a_byte = 2;
inline constexpr unsigned bits_of_a_digit_of_base_64 = 6;
inline constexpr std::size_t digits_of_a_group_of_base_64 = 4;
inline constexpr char32_t last_printable_character = 0x7e;
inline constexpr std::string_view alphabet_of_base_64 =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

constexpr bool is_a_digit_of(int base, char c) noexcept
{
    return base == base_sixteen ? is_a_hexadecimal_digit(c) : c >= '0' && c < '0' + base;
}
inline constexpr std::uint8_t no_digit_of_base_64 = 0xff;
inline constexpr auto values_of_the_digits_of_base_64 = [] {
    std::array<std::uint8_t, std::size_t{std::numeric_limits<std::uint8_t>::max()} + 1> values{};
    std::ranges::fill(values, no_digit_of_base_64);
    for (const auto [value, digit] : std::views::zip(std::views::iota(std::uint8_t{0}), alphabet_of_base_64))
        std::span{values}.subspan(to_uint8(digit)).front() = value;
    std::span{values}.subspan(to_uint8('-')).front() = std::span{values}.subspan(to_uint8('+')).front();
    std::span{values}.subspan(to_uint8('_')).front() = std::span{values}.subspan(to_uint8('/')).front();
    return values;
}();
constexpr std::uint8_t value_of_the_digit_of_base_64(char digit) noexcept
{
    return std::span{values_of_the_digits_of_base_64}.subspan(to_uint8(digit)).front();
}

struct epoch_based_time {
    std::int64_t seconds;
    std::string_view digits_of_the_fraction;
};

inline std::optional<epoch_based_time> epoch_based_time_of(std::string_view text) noexcept
{
    const std::optional<date_time_in_a_text> found = date_time_of(text, date_time_of_rfc3339);
    if (!found) [[unlikely]]
        return std::nullopt;
    return epoch_based_time{found->instant().time_since_epoch().count(), found->digits_of_the_fraction};
}

inline std::string decimal_number_of(const epoch_based_time &time)
{
    const bool counts_back_from_the_next_second =
        time.seconds < 0 && !is_a_fraction_of_zero(time.digits_of_the_fraction);
    const std::int64_t magnitude =
        time.seconds < 0 ? -(time.seconds + (counts_back_from_the_next_second ? 1 : 0)) : time.seconds;
    const std::string digits{time.digits_of_the_fraction};
    return (time.seconds < 0 ? "-" : "") + std::to_string(magnitude) + '.' +
           (counts_back_from_the_next_second ? one_minus_the_fraction(digits) : digits);
}

enum class container_of_the_text : std::uint64_t {
    array,
    map,
    tag,
    sequence,
    b1,
    t1,
    h,
    b64,
    floating,
    dt,
    tagged_dt,
    ip,
    tagged_ip
};

constexpr bool joins_the_strings_inside(container_of_the_text kind) noexcept
{
    return kind >= container_of_the_text::b1;
}

enum class items_behind_a_prefix : std::uint8_t {
    none,
    strings_from_a_text_string,
    strings_from_a_byte_string,
    no_strings
};

struct open_container_of_the_text {
    container_of_the_text kind;
    std::size_t size_of_the_text_from_its_start;
    std::size_t place_in_the_message;
    std::uint64_t count_of_items;
    items_behind_a_prefix items;
};
using open_containers_of_the_text = std::array<open_container_of_the_text, greatest_count_of_open_containers>;
using room_for_the_open_containers = std::span<open_container_of_the_text, greatest_count_of_open_containers>;

constexpr std::string_view token_that_closes(container_of_the_text kind) noexcept
{
    return kind == container_of_the_text::array ? "]"
           : kind == container_of_the_text::map ? "}"
           : kind == container_of_the_text::tag ? ")"
                                                : ">>";
}

constexpr std::optional<container_of_the_text> container_of_the_prefix(std::string_view prefix) noexcept
{
    if (prefix == "h")
        return container_of_the_text::h;
    if (prefix == "b64")
        return container_of_the_text::b64;
    if (prefix == "t1")
        return container_of_the_text::t1;
    if (prefix == "b1")
        return container_of_the_text::b1;
    if (prefix == "float")
        return container_of_the_text::floating;
    if (prefix == "dt")
        return container_of_the_text::dt;
    if (prefix == "DT")
        return container_of_the_text::tagged_dt;
    if (prefix == "ip")
        return container_of_the_text::ip;
    if (prefix == "IP")
        return container_of_the_text::tagged_ip;
    return std::nullopt;
}

inline constexpr std::size_t size_of_a_block = 16;
inline constexpr std::size_t size_of_a_long_block = 64;
inline constexpr std::uint64_t high_bit_of_each_octet = 0x8080808080808080;
inline constexpr std::size_t room_behind_a_usual_item = 32;
inline constexpr std::size_t growth_for_a_part_of_an_item = 32;
inline constexpr std::size_t room_for_a_usual_string_with_escapes = 512;
inline constexpr std::size_t greatest_size_of_a_container_that_is_read_again = 256;
inline constexpr std::size_t growth_for_one_item = 256;
inline constexpr std::size_t growth_for_a_whole_text = 4096;

using block_of_characters = std::array<char, size_of_a_block>;
using words_of_a_block = std::array<std::uint64_t, size_of_a_block / sizeof(std::uint64_t)>;

template <std::same_as<bool>... T> constexpr bool any_holds(T... conditions) noexcept
{
    return (static_cast<unsigned>(conditions) | ...) != 0;
}
template <std::same_as<bool>... T> constexpr bool all_hold(T... conditions) noexcept
{
    return (static_cast<unsigned>(conditions) & ...) != 0;
}

[[gnu::always_inline]] constexpr block_of_characters first_block_of(std::string_view text) noexcept
{
    block_of_characters block{};
    if (text.size() >= size_of_a_block) [[likely]]
        std::ranges::copy(std::span<const char>{text}.first<size_of_a_block>(), block.begin());
    else
        std::ranges::copy(text, block.begin());
    return block;
}

template <class Predicate>
[[gnu::always_inline]] constexpr std::size_t place_of_the_first_in(const block_of_characters &block,
                                                                   Predicate predicate) noexcept
{
    constexpr std::uint8_t every_bit = std::numeric_limits<std::uint8_t>::max();
    auto octets = std::bit_cast<std::array<std::uint8_t, size_of_a_block>>(block);
    for (std::uint8_t &octet : octets)
        octet = predicate(octet) ? every_bit : std::uint8_t{0};
    const auto [first, second] = std::bit_cast<words_of_a_block>(octets);
    const auto bits_before = [](std::uint64_t half) {
        return static_cast<std::size_t>(std::endian::native == std::endian::little ? std::countr_zero(half)
                                                                                   : std::countl_zero(half));
    };
    return (bits_before(first) + (first == 0 ? bits_before(second) : 0)) / rfc8949::bits_of_a_byte;
}

struct plain_characters {
    std::size_t count;
    std::uint64_t high_bits;
    constexpr bool can_hold_characters_of_several_octets() const noexcept { return high_bits != 0; }
};

[[gnu::always_inline]] constexpr plain_characters plain_characters_at_the_start_of(std::string_view text,
                                                                                   char quote) noexcept
{
    const auto ends_them = [quote = to_uint8(quote)](std::uint8_t octet) {
        return any_holds(octet == quote, octet == to_uint8('\\'), octet < first_printable_character);
    };
    std::string_view rest = text;
    std::uint64_t bits_of_all = 0;
    for (;;) {
        const block_of_characters block = first_block_of(rest);
        for (const std::uint64_t word : std::bit_cast<words_of_a_block>(block))
            bits_of_all |= word;
        const std::size_t place = std::min(place_of_the_first_in(block, ends_them), rest.size());
        rest.remove_prefix(place);
        if (place != size_of_a_block) [[likely]]
            return {text.size() - rest.size(), bits_of_all & high_bit_of_each_octet};
        while (rest.size() >= size_of_a_long_block) {
            std::uint8_t is_found = 0;
            std::uint8_t bits_of_the_block = 0;
            for (const char c : std::span<const char>{rest}.first<size_of_a_long_block>()) {
                is_found |= static_cast<std::uint8_t>(ends_them(to_uint8(c)));
                bits_of_the_block |= to_uint8(c);
            }
            if (is_found != 0)
                break;
            bits_of_all |= bits_of_the_block;
            rest.remove_prefix(size_of_a_long_block);
        }
    }
}

inline constexpr std::size_t octets_before_a_tail = rfc3629::most_octets_of_a_character - 1;
inline constexpr std::uint8_t least_first_octet_of_two = 0xc2;
inline constexpr std::uint8_t least_tail_behind_e0 = 0xa0;
inline constexpr std::uint8_t first_octet_of_the_surrogates = 0xed;
inline constexpr std::uint8_t first_tail_of_the_surrogates = 0xa0;
inline constexpr std::uint8_t least_tail_behind_f0 = 0x90;
inline constexpr std::uint8_t greatest_first_octet = 0xf4;
inline constexpr std::uint8_t greatest_tail_behind_f4 = 0x8f;

constexpr bool is_out_of_place_in_utf8(std::uint8_t octet, std::uint8_t first_before,
                                       std::uint8_t second_before, std::uint8_t third_before) noexcept
{
    const bool is_a_tail = all_hold(octet >= rfc3629::tail_octet, octet < rfc3629::first_octet_of_two);
    const bool must_be_a_tail =
        any_holds(first_before >= rfc3629::first_octet_of_two, second_before >= rfc3629::first_octet_of_three,
                  third_before >= rfc3629::first_octet_of_four);
    return any_holds(
        is_a_tail != must_be_a_tail,
        all_hold(octet >= rfc3629::first_octet_of_two, octet < least_first_octet_of_two),
        all_hold(first_before == rfc3629::first_octet_of_three, octet < least_tail_behind_e0),
        all_hold(first_before == first_octet_of_the_surrogates, octet >= first_tail_of_the_surrogates),
        all_hold(first_before == rfc3629::first_octet_of_four, octet < least_tail_behind_f0),
        all_hold(first_before == greatest_first_octet, octet > greatest_tail_behind_f4),
        octet > greatest_first_octet);
}

[[gnu::always_inline]] constexpr bool
goes_on_in_utf8(std::span<const char, octets_before_a_tail + size_of_a_block> text) noexcept
{
    using octets = std::array<std::uint8_t, size_of_a_block>;
    const auto octets_at = [text]<std::size_t place>() {
        std::array<char, size_of_a_block> block{};
        std::ranges::copy(text.template subspan<place, size_of_a_block>(), block.begin());
        return std::bit_cast<octets>(block);
    };
    const octets third_before = octets_at.template operator()<0>();
    const octets second_before = octets_at.template operator()<1>();
    const octets first_before = octets_at.template operator()<2>();
    octets octets_to_check = octets_at.template operator()<3>();
    auto first = std::span{first_before}.begin();
    auto second = std::span{second_before}.begin();
    auto third = std::span{third_before}.begin();
    for (std::uint8_t &octet : octets_to_check)
        octet = is_out_of_place_in_utf8(octet, *first++, *second++, *third++) ? 1 : 0;
    const auto [front, back] = std::bit_cast<words_of_a_block>(octets_to_check);
    return (front | back) == 0;
}

constexpr bool holds_only_characters_of_utf8(std::string_view text) noexcept
{
    std::span<const char> rest{text};
    while (!rest.empty()) {
        const std::size_t count = first_character_of(rest).count_of_octets;
        if (count == 0) [[unlikely]]
            return false;
        rest = rest.subspan(count);
    }
    return true;
}

CBOR_NOINLINE constexpr bool ends_in_utf8(std::span<const char> text, std::size_t count) noexcept
{
    constexpr std::size_t size_of_a_step = octets_before_a_tail + size_of_a_block;
    if (text.size() < count + octets_before_a_tail || text.size() < size_of_a_step)
        return holds_only_characters_of_utf8(std::string_view{text.last(count)});
    for (std::span<const char> rest = text.last(count + octets_before_a_tail); rest.size() > size_of_a_step;
         rest = rest.subspan(size_of_a_block))
        if (!goes_on_in_utf8(rest.first<size_of_a_step>())) [[unlikely]]
            return false;
    return goes_on_in_utf8(text.last<size_of_a_step>());
}

inline constexpr std::size_t digits_of_a_usual_exponent = 4;

template <byte_of_a_message B> class message_with_room
{
  public:
    message_with_room(std::vector<B> &destination, std::size_t growth, std::size_t size_of_the_text)
        : whole{destination}, used{destination.size()}, least_growth{growth},
          greatest_growth{size_of_the_text + growth_for_one_item}
    {
    }
    std::size_t size() const noexcept { return used; }
    std::span<B> written() noexcept { return std::span{whole}.first(used); }
    std::span<B> room() noexcept { return std::span{whole}.subspan(used); }
    std::span<B> written_and_room() noexcept { return std::span{whole}; }
    void shrink_to(std::size_t size) noexcept { used = size; }
    void make_room_where_none_is_left()
    {
        if (used == whole.size()) [[unlikely]]
            make_room_for(used == whole.capacity() ? 1 : 0);
    }

    template <std::ranges::contiguous_range R> void put(const R &bytes)
    {
        const std::span<const std::ranges::range_value_t<R>> added{bytes};
        if (room().size() < added.size()) [[unlikely]]
            make_room_for(added.size());
        std::ranges::copy(view_as<B>(added), room().begin());
        used += added.size();
    }
    void put_head(const shortest_head &head) { put(head.used()); }
    void insert_at(std::size_t place, std::span<const std::byte> bytes)
    {
        if (bytes.empty())
            return;
        const std::size_t size_before = used;
        put(bytes);
        const std::span<B> behind = written().subspan(place);
        std::ranges::copy_backward(behind.first(size_before - place), behind.end());
        std::ranges::copy(view_as<B>(bytes), behind.begin());
    }
    void erase_at(std::size_t place) noexcept
    {
        const std::span<B> behind = written().subspan(place);
        std::ranges::copy(behind.subspan(1), behind.begin());
        --used;
    }

  private:
    CBOR_NOINLINE void make_room_for(std::size_t added)
    {
        const std::size_t least = used + added;
        const bool is_reserved = least <= whole.capacity();
        const bool is_for_a_part = least_growth == growth_for_a_part_of_an_item;
        const std::size_t first_growth =
            is_reserved && !is_for_a_part ? growth_for_a_whole_text : least_growth;
        const std::size_t most = least + std::min(greatest_growth, std::max(least, first_growth));
        whole.resize(is_reserved ? std::min(most, whole.capacity()) : most);
    }

    std::vector<B> &whole;
    std::size_t used;
    std::size_t least_growth;
    std::size_t greatest_growth;
};

inline constexpr std::size_t count_of_octets = std::size_t{std::numeric_limits<std::uint8_t>::max()} + 1;
inline constexpr auto plain_characters_of_ascii = [] {
    std::array<bool, count_of_octets> are_plain{};
    for (unsigned octet = first_printable_character; octet < rfc3629::tail_octet; ++octet)
        element_at(are_plain, octet) = octet != '"' && octet != '\\';
    return are_plain;
}();
constexpr bool is_a_plain_character_of_ascii(char c) noexcept
{
    return element_at(plain_characters_of_ascii, to_uint8(c));
}

[[gnu::always_inline]] constexpr std::size_t
count_of_plain_characters_in(std::span<const char, size_of_a_block> block) noexcept
{
    std::size_t count = 0;
    const auto is_plain = [&count](char c, std::size_t place) __attribute__((always_inline)) {
        if (!is_a_plain_character_of_ascii(c))
            return false;
        count = place + 1;
        return true;
    };
    [block, &is_plain]<std::size_t... places>(std::index_sequence<places...>) __attribute__((always_inline)) {
        std::ignore = (is_plain(block.template subspan<places>().front(), places) && ...);
    }(std::make_index_sequence<size_of_a_block>{});
    return count;
}

inline constexpr std::size_t size_of_the_head_of_a_usual_string_with_escapes = 2;
inline constexpr auto meanings_of_the_short_escapes = [] {
    std::array<char, count_of_octets> meanings{};
    constexpr std::string_view letters = "\"\\/bfnrt";
    constexpr std::string_view characters = "\"\\/\b\f\n\r\t";
    for (const auto [letter, character] : std::views::zip(letters, characters))
        element_at(meanings, to_uint8(letter)) = character;
    return meanings;
}();

enum class end_of_a_text : bool { needs_a_character, ends_an_item };

[[gnu::always_inline]] inline bool can_stand_behind_a_number_or_a_word(std::string_view text,
                                                                       end_of_a_text end) noexcept
{
    if (text.empty()) [[unlikely]]
        return end == end_of_a_text::ends_an_item;
    const char c = text.front();
    return c == ',' || c == '}' || c == ']' || is_a_character_of_the_blank_space(to_uint8(c));
}

[[gnu::always_inline]] inline std::string_view behind_the_word(std::string_view word,
                                                               std::uint8_t information,
                                                               std::string_view text, end_of_a_text end,
                                                               head &found) noexcept
{
    if (!text.starts_with(word)) [[unlikely]]
        return {};
    const std::string_view behind = behind_the_first(word.size(), text);
    if (!can_stand_behind_a_number_or_a_word(behind, end)) [[unlikely]]
        return {};
    found = {major_type::simple_or_float, information, information};
    return behind;
}

[[gnu::always_inline]] inline std::string_view behind_a_word(std::string_view text, end_of_a_text end,
                                                             head &found) noexcept
{
    switch (text.front()) {
    case 't':
        return behind_the_word("true", rfc8949::information_of_true, text, end, found);
    case 'f':
        return behind_the_word("false", rfc8949::information_of_false, text, end, found);
    case 'n':
        return behind_the_word("null", rfc8949::information_of_null, text, end, found);
    default:
        return {};
    }
}

CBOR_NOINLINE std::optional<double> number_in(std::string_view digits) noexcept
{
    double number = 0;
    return number_of_the_digits(digits, number) == std::errc{} ? std::optional{number} : std::nullopt;
}

template <class TakesAnInteger, class TakesADouble>
[[gnu::always_inline]] inline std::string_view behind_a_number(std::string_view text, end_of_a_text end,
                                                               TakesAnInteger takes_an_integer,
                                                               TakesADouble takes_a_double) noexcept
{
    const bool is_negative = text.front() == '-';
    const std::string_view digits = behind_the_first(is_negative ? 1 : 0, text);
    const run_of_digits whole_part = digits_at_the_start_of(digits, 0);
    if (whole_part.count == 0 || (whole_part.count > 1 && digits.front() == '0')) [[unlikely]]
        return {};
    std::string_view behind = behind_the_first(whole_part.count, digits);
    if (can_stand_behind_a_number_or_a_word(behind, end)) {
        if (whole_part.count > digits_that_always_fit) [[unlikely]]
            return {};
        const bool is_below_zero = is_negative && whole_part.number != 0;
        takes_an_integer(is_below_zero ? major_type::negative_integer : major_type::unsigned_integer,
                         whole_part.number - (is_below_zero ? 1 : 0));
        return behind;
    }
    std::uint64_t significand = whole_part.number;
    std::size_t count_of_digits = whole_part.count;
    std::int64_t exponent = 0;
    if (behind.starts_with('.')) {
        behind.remove_prefix(1);
        const run_of_digits fraction = digits_at_the_start_of(behind, significand);
        if (fraction.count == 0) [[unlikely]]
            return {};
        behind.remove_prefix(fraction.count);
        significand = fraction.number;
        count_of_digits += fraction.count;
        exponent = -static_cast<std::int64_t>(fraction.count);
    }
    if (!behind.empty() && (behind.front() == 'e' || behind.front() == 'E')) {
        behind.remove_prefix(1);
        const bool is_below_one = behind.starts_with('-');
        if (is_below_one || behind.starts_with('+'))
            behind.remove_prefix(1);
        const run_of_digits written = digits_at_the_start_of(behind, 0);
        if (written.count == 0 || written.count > digits_of_a_usual_exponent) [[unlikely]]
            return {};
        behind.remove_prefix(written.count);
        const auto power = static_cast<std::int64_t>(written.number);
        exponent += is_below_one ? -power : power;
    }
    if (!can_stand_behind_a_number_or_a_word(behind, end)) [[unlikely]]
        return {};
    std::optional<double> number;
    if (count_of_digits <= digits_that_always_fit) [[likely]]
        number = nearest_double_of(significand, exponent);
    if (!number) [[unlikely]]
        number = number_in(std::string_view{digits.begin(), behind.begin()});
    if (!number) [[unlikely]]
        return {};
    takes_a_double(is_negative ? -*number : *number);
    return behind;
}

template <byte_of_a_message B> struct place_of_the_reader {
    std::string_view rest;
    std::span<B> room;
    std::size_t depth = 0;
    bool is_before_an_item = true;
    separator_of_the_items before_the_next = separator_of_the_items::is_complete;
    std::size_t size_behind_the_whole_items = 0;
    bool ends_behind_an_item = false;
};

template <byte_of_a_message B> class reader_of_the_usual_items
{
  public:
    reader_of_the_usual_items(std::string_view text, std::span<B> message, room_for_the_open_containers open,
                              const place_of_the_reader<B> &start) noexcept
        : whole_text{text}, all{message}, containers{open}, rest{start.rest}, room{start.room},
          depth{start.depth}, before_the_next{start.before_the_next},
          size_behind_the_whole_items{start.size_behind_the_whole_items},
          ends_behind_an_item{start.ends_behind_an_item}
    {
        if (depth != 0) {
            goes_on_in(element_at(containers, depth - 1));
        }
    }

    [[gnu::always_inline]] place_of_the_reader<B> reads(bool starts_before_an_item) noexcept
    {
        const bool is_the_value_behind_a_key = is_a_map && count % 2 != 0;
        if (!starts_before_an_item && is_a_map && !is_the_value_behind_a_key) [[unlikely]]
            return stops(false);
        bool is_behind_an_item = !starts_before_an_item;
        bool is_behind_a_key = is_the_value_behind_a_key && starts_before_an_item;
        for (;;) {
            if (!is_behind_an_item) {
                if (rest.empty() || room.size() < room_behind_a_usual_item) [[unlikely]]
                    return stops(true);
                if (is_a_map && !is_behind_a_key) {
                    if (rest.front() != '"' || !takes_a_string()) [[unlikely]]
                        return stops(true);
                    const std::string_view behind = behind_the_blank_characters_of(rest);
                    if (!behind.starts_with(':')) [[unlikely]]
                        return stops(false);
                    const std::string_view at_the_value =
                        behind_the_blank_characters_of(behind_the_first(1, behind));
                    if (is_at_the_end_or_at_a_comment(at_the_value)) [[unlikely]]
                        return stops(false);
                    rest = at_the_value;
                    ++count;
                    if (room.size() < room_behind_a_usual_item) [[unlikely]]
                        return stops(true);
                }
                is_behind_a_key = false;
                const char first = rest.front();
                if (first == '"') {
                    if (!takes_a_string()) [[unlikely]]
                        return stops(true);
                } else if (first == '{' || first == '[') {
                    const std::string_view behind = behind_the_blank_characters_of(behind_the_first(1, rest));
                    if (depth == containers.size() || is_at_the_end_or_at_a_comment(behind) ||
                        behind.front() == '_') [[unlikely]]
                        return stops(true);
                    opens(first == '{');
                    rest = behind;
                    if (behind.front() != (first == '{' ? '}' : ']')) [[likely]]
                        continue;
                    rest = behind_the_first(1, behind);
                    closes();
                } else if (first <= '9') {
                    if (!takes_a_number()) [[unlikely]]
                        return stops(true);
                } else if (!takes_a_word()) [[unlikely]] {
                    return stops(true);
                }
            }
            is_behind_an_item = false;
            for (;;) {
                const std::string_view behind = behind_the_blank_characters_of(rest);
                if (is_at_the_end_or_at_a_comment(behind)) [[unlikely]]
                    return stops(false);
                const char next = behind.front();
                if (depth == 0) [[unlikely]] {
                    if (ends_behind_an_item || behind.size() == rest.size() || next == ',')
                        return stops(false);
                    size_behind_the_whole_items = all.size() - room.size();
                    before_the_next = separator_of_the_items::is_a_blank;
                    rest = behind;
                    break;
                }
                const char bracket = is_a_map ? '}' : ']';
                if (next == ',') [[likely]] {
                    const std::string_view at_the_next =
                        behind_the_blank_characters_of(behind_the_first(1, behind));
                    if (is_at_the_end_or_at_a_comment(at_the_next) || at_the_next.front() == bracket ||
                        !(is_a_map || is_an_array)) [[unlikely]]
                        return stops(false);
                    rest = at_the_next;
                    ++count;
                    break;
                }
                if (next != bracket || !(is_a_map || is_an_array) || room.size() < room_behind_a_usual_item)
                    [[unlikely]]
                    return stops(false);
                rest = behind_the_first(1, behind);
                ++count;
                closes();
                const bool is_behind_a_container_as_a_key = is_a_map && count % 2 == 0;
                if (is_behind_a_container_as_a_key) [[unlikely]]
                    return stops(false);
            }
        }
    }

  private:
    struct place_behind_an_item {
        std::string_view rest;
        std::span<B> room;
        bool is_read = false;
    };

    [[gnu::always_inline]] place_of_the_reader<B> stops(bool is_before_an_item) noexcept
    {
        keeps_the_count_of_the_innermost();
        return {rest,
                room,
                depth,
                is_before_an_item,
                before_the_next,
                size_behind_the_whole_items,
                ends_behind_an_item};
    }

    static constexpr bool is_at_the_end_or_at_a_comment(std::string_view text) noexcept
    {
        return text.empty() || text.front() == '#' || text.front() == '/';
    }

    [[gnu::always_inline]] void keeps_the_count_of_the_innermost() noexcept
    {
        if (depth != 0)
            element_at(containers, depth - 1).count_of_items = count;
    }

    [[gnu::always_inline]] void opens(bool opens_a_map) noexcept
    {
        keeps_the_count_of_the_innermost();
        place = all.size() - room.size();
        element_at(containers,
                   depth) = {opens_a_map ? container_of_the_text::map : container_of_the_text::array,
                             rest.size(), place, 0, items_behind_a_prefix::none};
        ++depth;
        is_a_map = opens_a_map;
        is_an_array = !opens_a_map;
        count = 0;
        room = room.subspan(rfc8949::size_of_initial_byte);
    }

    [[gnu::always_inline]] void closes() noexcept
    {
        const std::uint64_t argument = is_a_map ? count / 2 : count;
        const major_type major = is_a_map ? major_type::map : major_type::array;
        if (argument < rfc8949::least_information_with_following_bytes) [[likely]]
            element_at(all, place) = cast_to<B>(initial_byte_as_a_byte(major, argument));
        else
            room = room_behind_a_long_head(all, room, place, head_in_shortest_form(major, argument));
        --depth;
        is_a_map = is_an_array = false;
        if (depth != 0)
            goes_on_in(element_at(containers, depth - 1));
    }

    [[gnu::always_inline]] void goes_on_in(const open_container_of_the_text &innermost) noexcept
    {
        is_a_map = innermost.kind == container_of_the_text::map;
        is_an_array = innermost.kind == container_of_the_text::array;
        count = innermost.count_of_items;
        place = innermost.place_in_the_message;
    }

    static constexpr std::byte initial_byte_as_a_byte(major_type major, std::uint64_t argument) noexcept
    {
        return static_cast<std::byte>(initial_byte_of(major, static_cast<unsigned>(argument)));
    }

    CBOR_NOINLINE static std::span<B> room_behind_a_long_head(std::span<B> all, std::span<B> room,
                                                              std::size_t place, shortest_head head) noexcept
    {
        const std::span<B> from_the_head = all.subspan(place);
        const std::span<const std::byte> argument = head.used().subspan(rfc8949::size_of_initial_byte);
        const std::span<B> content =
            from_the_head.first(from_the_head.size() - room.size()).subspan(rfc8949::size_of_initial_byte);
        const std::span<B> room_left = room.subspan(argument.size());
        std::ranges::copy_backward(content,
                                   from_the_head.first(from_the_head.size() - room_left.size()).end());
        from_the_head.front() = cast_to<B>(head.bytes.front());
        copy_as(argument, content);
        return room_left;
    }

    [[gnu::always_inline]] static std::span<B> puts_the_long_head(shortest_head head,
                                                                  std::span<B> to) noexcept
    {
        copy_as(std::span<const std::byte>{head.bytes}, to);
        return to.subspan(head.size);
    }
    [[gnu::always_inline]] static std::span<B> puts_the_head(major_type major, std::uint64_t argument,
                                                             std::span<B> to) noexcept
    {
        if (argument < rfc8949::least_information_with_following_bytes) [[likely]] {
            to.front() = cast_to<B>(initial_byte_as_a_byte(major, argument));
            return to.subspan(rfc8949::size_of_initial_byte);
        }
        return puts_the_long_head(head_in_shortest_form(major, argument), to);
    }
    [[gnu::always_inline]] static std::span<B> puts_the_number(double number, std::span<B> to) noexcept
    {
        constexpr std::uint64_t bits_that_only_a_double_has = 0x1fffffff;
        const auto bits = std::bit_cast<std::uint64_t>(number);
        if ((bits & bits_that_only_a_double_has) != 0) [[likely]] {
            constexpr std::uint8_t initial_byte_of_a_double = 0xfb;
            const auto bytes = std::bit_cast<std::array<std::byte, sizeof(double)>>(
                std::endian::native == std::endian::little ? std::byteswap(bits) : bits);
            to.front() = cast_to<B>(std::byte{initial_byte_of_a_double});
            copy_as(std::span<const std::byte>{bytes}, to.subspan(rfc8949::size_of_initial_byte));
            return to.subspan(rfc8949::size_of_initial_byte + sizeof(double));
        }
        return puts_the_long_head(float_in_shortest_form(bits), to);
    }

    [[gnu::always_inline]] bool takes_a_string() noexcept
    {
        const std::string_view content_and_rest = behind_the_first(1, rest);
        std::size_t count_of_plain_characters = 0;
        if (content_and_rest.size() > size_of_a_block + 1) [[likely]] {
            const auto block = std::span<const char>{content_and_rest}.first<size_of_a_block>();
            count_of_plain_characters = count_of_plain_characters_in(block);
            const std::string_view behind = behind_the_first(count_of_plain_characters, content_and_rest);
            if (behind.front() == '"' && behind_the_first(1, behind).front() != '_') [[likely]] {
                room = puts_the_head(major_type::text_string, count_of_plain_characters, room);
                copy_as(std::span<const char>{first_block_of(content_and_rest)}, room);
                room = room.subspan(count_of_plain_characters);
                rest = behind_the_first(1, behind);
                return true;
            }
        } else {
            const std::span<B> room_of_the_content = room.subspan(rfc8949::size_of_initial_byte);
            for (const char c : content_and_rest | std::views::take(size_of_a_block)) {
                if (!is_a_plain_character_of_ascii(c))
                    break;
                element_at(room_of_the_content, count_of_plain_characters) =
                    cast_to<B>(static_cast<std::byte>(c));
                ++count_of_plain_characters;
            }
            const std::string_view behind = behind_the_first(count_of_plain_characters, content_and_rest);
            if (behind.starts_with('"') && !behind_the_first(1, behind).starts_with('_')) [[likely]] {
                room = puts_the_head(major_type::text_string, count_of_plain_characters, room)
                           .subspan(count_of_plain_characters);
                rest = behind_the_first(1, behind);
                return true;
            }
        }
        const place_behind_an_item place_behind =
            behind_a_long_string(whole_text, rest, count_of_plain_characters, room);
        rest = place_behind.rest;
        room = place_behind.room;
        return place_behind.is_read;
    }

    CBOR_NOINLINE [[gnu::flatten]] static place_behind_an_item
    behind_a_long_string(std::string_view whole_text, std::string_view text,
                         std::size_t count_of_plain_characters, std::span<B> to) noexcept
    {
        const place_behind_an_item nothing{text, to, false};
        const std::span<const char> whole{whole_text};
        const std::string_view content_and_rest = behind_the_first(1, text);
        plain_characters content = plain_characters_at_the_start_of(
            behind_the_first(count_of_plain_characters, content_and_rest), '"');
        content.count += count_of_plain_characters;
        const std::string_view behind = behind_the_first(content.count, content_and_rest);
        if (behind.empty() || to.size() < content.count + room_behind_a_usual_item) [[unlikely]]
            return nothing;
        if (behind.front() != '"')
            return behind_a_string_with_escapes(whole_text, text, to);
        const std::string_view behind_the_quote = behind_the_first(1, behind);
        if (content.can_hold_characters_of_several_octets() &&
            !ends_in_utf8(whole.first(whole.size() - behind_the_quote.size()), content.count + 1))
            [[unlikely]]
            return nothing;
        if (behind_the_quote.starts_with('_')) [[unlikely]]
            return nothing;
        const std::span<B> room_of_the_content = puts_the_head(major_type::text_string, content.count, to);
        copy_as(std::span<const char>{content_and_rest}.first(content.count), room_of_the_content);
        return {behind_the_quote, room_of_the_content.subspan(content.count), true};
    }

  public:
    static place_behind_an_item behind_a_string_with_escapes(std::string_view whole_text,
                                                             std::string_view text, std::span<B> to) noexcept
    {
        const std::span<B> room_of_the_content = to.subspan(size_of_the_head_of_a_usual_string_with_escapes);
        const auto [rest, room_left, is_read] =
            behind_the_content_of_a_string_with_escapes(whole_text, text, room_of_the_content);
        if (!is_read) [[unlikely]]
            return {text, to, false};
        const std::size_t size = room_of_the_content.size() - room_left.size();
        const shortest_head head = head_in_shortest_form(major_type::text_string, size);
        const std::span<B> behind_the_head = to.subspan(head.size);
        if (head.size > size_of_the_head_of_a_usual_string_with_escapes)
            std::ranges::copy_backward(room_of_the_content.first(size), behind_the_head.first(size).end());
        else if (head.size < size_of_the_head_of_a_usual_string_with_escapes)
            std::ranges::copy(room_of_the_content.first(size), behind_the_head.begin());
        copy_as(head.used(), to);
        return {rest, behind_the_head.subspan(size), true};
    }

    CBOR_NOINLINE [[gnu::flatten]] static place_behind_an_item
    behind_the_content_of_a_string_with_escapes(std::string_view whole_text, std::string_view text,
                                                std::span<B> room_of_the_content) noexcept
    {
        const place_behind_an_item nothing{text, room_of_the_content, false};
        const std::span<const char> whole{whole_text};
        std::span<B> room_left = room_of_the_content;
        std::uint64_t high_bits = 0;
        const auto ends_a_part = [](std::uint8_t octet) {
            return any_holds(octet == to_uint8('"'), octet == to_uint8('\\'),
                             octet < first_printable_character);
        };
        for (characters_to_read characters{behind_the_first(1, text)};;) {
            const block_of_characters block = first_block_of(characters.remaining());
            const std::size_t count_in_the_block =
                std::min(place_of_the_first_in(block, ends_a_part), characters.remaining().size());
            if (room_left.size() < size_of_a_block + room_behind_a_usual_item) [[unlikely]]
                return nothing;
            for (const std::uint64_t word : std::bit_cast<words_of_a_block>(block))
                high_bits |= word & high_bit_of_each_octet;
            copy_as(std::span<const char>{block}, room_left);
            room_left = room_left.subspan(count_in_the_block);
            characters = characters_to_read{behind_the_first(count_in_the_block, characters.remaining())};
            if (count_in_the_block == size_of_a_block)
                continue;
            if (characters.is_at_the_end()) [[unlikely]]
                return nothing;
            if (characters.is_at('\\') && characters.remaining().size() > 1) {
                const std::string_view at_the_letter = behind_the_first(1, characters.remaining());
                const char meaning =
                    element_at(meanings_of_the_short_escapes, to_uint8(at_the_letter.front()));
                if (meaning != '\0') [[likely]] {
                    room_left.front() = cast_to<B>(static_cast<std::byte>(meaning));
                    room_left = room_left.subspan(1);
                    characters = characters_to_read{behind_the_first(1, at_the_letter)};
                    continue;
                }
            }
            if (characters.takes('"')) {
                const std::string_view behind = characters.remaining();
                if (high_bits != 0 && !ends_in_utf8(whole.first(whole.size() - behind.size()),
                                                    text.size() - behind.size())) [[unlikely]]
                    return nothing;
                if (behind.starts_with('_')) [[unlikely]]
                    return nothing;
                return {behind, room_left, true};
            }
            if (characters.takes('\r'))
                continue;
            if (characters.takes('\n')) {
                room_left.front() = cast_to<B>(std::byte{'\n'});
                room_left = room_left.subspan(1);
                continue;
            }
            const std::optional<char32_t> character = characters.take_the_number_of_an_escape(
                {.quote = '"', .has_a_slash = true, .has_a_number_in_braces = true});
            if (!character || !is_a_unicode_scalar_value(*character)) [[unlikely]]
                return nothing;
            const octets_of_a_character octets = octets_of(*character);
            copy_as(octets.used(), room_left);
            room_left = room_left.subspan(octets.count);
        }
    }

  private:
    [[gnu::always_inline]] bool takes_a_word() noexcept
    {
        head found{};
        const std::string_view behind = behind_a_word(rest, end_of_a_text::needs_a_character, found);
        if (behind.data() == nullptr) [[unlikely]]
            return false;
        rest = behind;
        room.front() = cast_to<B>(initial_byte_as_a_byte(found.major, found.argument));
        room = room.subspan(rfc8949::size_of_initial_byte);
        return true;
    }

    [[gnu::always_inline]] bool takes_a_number() noexcept
    {
        const std::string_view behind = behind_a_number(
            rest, end_of_a_text::needs_a_character,
            [this](major_type major, std::uint64_t argument)
                __attribute__((always_inline)) { room = puts_the_head(major, argument, room); },
            [this](double number) __attribute__((always_inline)) { room = puts_the_number(number, room); });
        if (behind.data() == nullptr) [[unlikely]]
            return false;
        rest = behind;
        return true;
    }

    std::string_view whole_text;
    std::span<B> all;
    room_for_the_open_containers containers;
    std::string_view rest;
    std::span<B> room;
    std::size_t depth;
    std::uint64_t count = 0;
    std::size_t place = 0;
    bool is_a_map = false;
    bool is_an_array = false;
    separator_of_the_items before_the_next;
    std::size_t size_behind_the_whole_items;
    bool ends_behind_an_item;
};

template <byte_of_a_message B>
[[gnu::flatten]] CBOR_NOINLINE place_of_the_reader<B>
behind_the_usual_items(std::string_view text, std::span<B> message, room_for_the_open_containers containers,
                       place_of_the_reader<B> start) noexcept
{
    reader_of_the_usual_items<B> local{text, message, containers, start};
    return local.reads(start.is_before_an_item);
}

inline constexpr auto first_characters_of_the_usual_items = [] {
    constexpr std::string_view characters = "\"{[-0123456789tfn,]} \t\n\r";
    std::array<bool, count_of_octets> are_first{};
    for (const char c : characters)
        element_at(are_first, to_uint8(c)) = true;
    return are_first;
}();

enum class output_of_the_notation : std::uint8_t { is_a_message, is_one_item, is_nothing };

constexpr head head_of_the_number(double number) noexcept
{
    return {.major = major_type::simple_or_float,
            .information = rfc8949::information_of_double_precision,
            .argument = std::bit_cast<std::uint64_t>(number)};
}
constexpr head head_of_the_simple_value(std::uint8_t number) noexcept
{
    return {.major = major_type::simple_or_float,
            .information = std::min(number, rfc8949::least_information_with_following_bytes),
            .argument = number};
}
constexpr head head_of_the_tag(std::uint64_t number) noexcept
{
    return {.major = major_type::tag, .information = 0, .argument = number};
}
constexpr shortest_head encoded_head_of(const head &found) noexcept
{
    const bool is_a_number = found.major == major_type::simple_or_float &&
                             found.information == rfc8949::information_of_double_precision;
    return is_a_number ? float_in_shortest_form(found.argument)
                       : head_in_shortest_form(found.major, found.argument);
}

constexpr const container_of_a_text *container_that_starts_at(std::size_t size_of_the_text,
                                                              const containers_of_a_text &containers) noexcept
{
    const auto place = std::ranges::lower_bound(containers, size_of_the_text, std::ranges::greater{},
                                                &container_of_a_text::size_of_the_text);
    return place != containers.end() && place->size_of_the_text == size_of_the_text ? &*place : nullptr;
}

inline head head_of(const shortest_head &encoded) noexcept
{
    head found{};
    std::ignore = read_head(start_at(encoded.used()), found);
    return found;
}

constexpr head head_of_the_integer(std::int64_t number) noexcept
{
    return number < 0 ? head{.major = major_type::negative_integer,
                             .information = 0,
                             .argument = static_cast<std::uint64_t>(-1 - number)}
                      : head{.major = major_type::unsigned_integer,
                             .information = 0,
                             .argument = static_cast<std::uint64_t>(number)};
}

template <byte_of_a_message B> class reader_of_the_notation
{
  public:
    reader_of_the_notation(std::vector<B> &destination, std::string_view notation,
                           separator_of_the_items before, room_for_the_open_containers open,
                           std::size_t growth = growth_for_a_whole_text)
        : message{destination, growth, notation.size()}, text{notation}, whole_text{notation},
          before_the_next{before}, size_behind_the_whole_items{message.size()}, containers{open}
    {
    }
    reader_of_the_notation(std::vector<B> &room_for_a_string, std::string_view notation,
                           room_for_the_open_containers open, heads_of_an_item &heads,
                           std::size_t containers_around_the_text)
        : message{room_for_a_string, growth_for_a_part_of_an_item, notation.size()}, text{notation},
          whole_text{notation}, before_the_next{separator_of_the_items::is_complete},
          size_behind_the_whole_items{0}, containers{open}, output{output_of_the_notation::is_one_item},
          greatest_count_of_containers{open.size() - containers_around_the_text}, heads_of_the_item{&heads}
    {
        message.shrink_to(0);
    }
    reader_of_the_notation(std::vector<B> &room_for_a_string, std::string_view notation,
                           room_for_the_open_containers open,
                           containers_of_a_text &containers_of_the_notation)
        : message{room_for_a_string, growth_for_a_part_of_an_item, notation.size()}, text{notation},
          whole_text{notation}, before_the_next{separator_of_the_items::is_complete},
          size_behind_the_whole_items{0}, containers{open}, output{output_of_the_notation::is_nothing},
          containers_that_were_read{&containers_of_the_notation}
    {
        message.shrink_to(0);
    }
    std::span<const B> content_of_the_string() noexcept
    {
        return message.written().subspan(std::min(place_of_the_content, message.size()));
    }
    std::size_t size_of_the_message() const noexcept { return message.size(); }
    std::size_t offset() const noexcept { return whole_text.size() - text.remaining().size(); }
    separator_of_the_items separator_before_the_next() const noexcept { return before_the_next; }
    std::size_t size_of_the_message_behind_the_whole_items() const noexcept
    {
        return size_behind_the_whole_items;
    }

    errc error() const noexcept
    {
        if (reason != errc{})
            return reason;
        if (text.is_at_the_end())
            return errc::unexpected_end;
        const std::span<const char> rest{text.remaining()};
        return !is_ascii(rest.front()) && first_character_of(rest).count_of_octets == 0 ? errc::invalid_utf8
                                                                                        : errc::not_valid_edn;
    }

    bool reads_the_item_that_starts_here()
    {
        ends_behind_an_item = true;
        return !text.is_at_the_end() && reads_the_items();
    }

    std::optional<place_of_an_item> reads_the_first_item()
    {
        if (!takes_the_blank_space()) [[unlikely]]
            return std::nullopt;
        const std::size_t start = offset();
        if (!reads_the_item_that_starts_here()) [[unlikely]]
            return std::nullopt;
        const std::optional<std::size_t> size_of_the_separator =
            size_of_the_separator_at_the_start_of(text.remaining());
        if (!size_of_the_separator) [[unlikely]]
            return std::nullopt;
        return place_of_an_item{start, offset() + *size_of_the_separator};
    }

    bool reads_the_sequence() { return takes_what_separates_two_items() && reads_the_items(); }

  private:
    bool reads_the_items()
    {
        for (bool is_before_an_item = true;;) {
            if (is_before_an_item && !text.is_at_the_end())
                message.make_room_where_none_is_left();
            if (is_at_a_character_of_the_usual_items())
                is_before_an_item = takes_the_usual_items(is_before_an_item);
            if (!is_before_an_item) {
                if ((ends_behind_an_item || text.is_at_the_end()) && count_of_open_containers == 0) {
                    before_the_next = separator_of_the_items::is_missing;
                    size_behind_the_whole_items = message.size();
                    return true;
                }
                if (!takes_what_stands_between_two_items(is_before_an_item)) [[unlikely]]
                    return false;
            } else if (text.is_at_the_end() && count_of_open_containers == 0) {
                return true;
            } else if (!takes_an_item_or_opens_a_container(is_before_an_item)) [[unlikely]] {
                return false;
            }
        }
    }

    bool writes_a_message() const noexcept
    {
        return output == output_of_the_notation::is_a_message || count_of_open_sequences != 0;
    }
    bool stands_behind_a_prefix() noexcept
    {
        return count_of_open_containers != 0 && joins_the_strings_inside(innermost().kind);
    }

    bool is_at_a_character_of_the_usual_items() noexcept
    {
        return !text.is_at_the_end() && writes_a_message() && !stands_behind_a_prefix() &&
               greatest_count_of_containers == containers.size() &&
               element_at(first_characters_of_the_usual_items, to_uint8(text.remaining().front()));
    }

    bool takes_an_item_or_opens_a_container(bool &is_before_an_item)
    {
        const std::size_t count_before = count_of_open_containers;
        is_before_an_item = false;
        if (!takes_a_scalar_or_opens_a_container()) [[unlikely]]
            return false;
        if (count_of_open_containers == count_before)
            return true;
        if (!takes_the_blank_space()) [[unlikely]]
            return false;
        is_before_an_item =
            innermost().kind == container_of_the_text::tag || !is_at_the_end_of_the_innermost();
        return is_before_an_item || closes_the_innermost();
    }

    bool takes_what_stands_between_two_items(bool &is_before_an_item)
    {
        if (count_of_open_containers != 0) {
            ++innermost().count_of_items;
            return takes_what_stands_behind_an_item(is_before_an_item);
        }
        before_the_next = separator_of_the_items::is_missing;
        if (is_behind_a_closing_bracket() || is_at_a_separator())
            size_behind_the_whole_items = message.size();
        if (!takes_what_separates_two_items()) [[unlikely]]
            return false;
        size_behind_the_whole_items = message.size();
        is_before_an_item = true;
        return true;
    }

    bool is_behind_a_closing_bracket() const noexcept
    {
        constexpr std::string_view closing_brackets = "]})";
        const std::span<const char> read = std::span<const char>{whole_text}.first(offset());
        return !read.empty() && closing_brackets.contains(read.back());
    }
    bool is_at_a_separator() const noexcept
    {
        constexpr std::string_view first_characters_of_a_separator = " \t\n\r,/#";
        return !text.is_at_the_end() && first_characters_of_a_separator.contains(text.remaining().front());
    }

    bool takes_what_separates_two_items() noexcept
    {
        const std::size_t size_before = text.remaining().size();
        if (!takes_the_blank_space()) [[unlikely]]
            return false;
        if (before_the_next == separator_of_the_items::is_missing && text.remaining().size() != size_before)
            before_the_next = separator_of_the_items::is_a_blank;
        if (before_the_next != separator_of_the_items::is_complete && text.takes(',')) {
            before_the_next = separator_of_the_items::is_complete;
            if (!takes_the_blank_space()) [[unlikely]]
                return false;
        }
        return text.is_at_the_end() || before_the_next != separator_of_the_items::is_missing;
    }
    bool fails_with(errc code) noexcept
    {
        reason = code;
        return false;
    }
    bool fails_at(std::string_view place, errc code) noexcept
    {
        text = characters_of_the_notation{place};
        return fails_with(code);
    }
    bool takes_the_blank_space() noexcept
    {
        text = characters_of_the_notation{behind_the_blank_characters_of(text.remaining())};
        return (!text.is_at('#') && !text.is_at('/')) || text.takes_the_blank_space(blank_of_the_notation);
    }

    open_container_of_the_text &innermost() noexcept
    {
        return std::span{containers}.first(count_of_open_containers).back();
    }
    bool is_at_the_end_of_the_innermost() noexcept
    {
        return text.remaining().starts_with(token_that_closes(innermost().kind));
    }

    template <byte From> void append(std::span<const From> bytes) { message.put(bytes); }
    void append(std::string_view characters) { append(std::span<const char>{characters}); }
    bool keeps_what_stands_here() const noexcept
    {
        return output == output_of_the_notation::is_one_item && count_of_open_containers == 0;
    }
    void keep(const head &found) noexcept
    {
        if (!keeps_what_stands_here())
            return;
        element_at(heads_of_the_item->heads, heads_of_the_item->count) = found;
        ++heads_of_the_item->count;
    }
    void note_the_item_behind_the_prefix(major_type major) noexcept
    {
        items_behind_a_prefix &items = innermost().items;
        if (major != major_type::text_string && major != major_type::byte_string)
            items = items_behind_a_prefix::no_strings;
        else if (items == items_behind_a_prefix::none)
            items = major == major_type::text_string ? items_behind_a_prefix::strings_from_a_text_string
                                                     : items_behind_a_prefix::strings_from_a_byte_string;
    }
    void append(const head &found)
    {
        if (stands_behind_a_prefix())
            note_the_item_behind_the_prefix(found.major);
        else if (writes_a_message())
            append(std::span<const std::byte>{encoded_head_of(found).used()});
        else
            keep(found);
    }
    void note_the_container_that_opens(std::size_t size_of_the_text, major_type major, std::uint64_t argument)
    {
        if (output == output_of_the_notation::is_nothing && count_of_open_sequences == 0)
            containers_that_were_read->push_back(
                {.size_of_the_text = size_of_the_text, .argument = argument, .major = major});
    }
    void note_the_end_of(const open_container_of_the_text &container)
    {
        if (output != output_of_the_notation::is_nothing || count_of_open_sequences != 0)
            return;
        const auto place =
            std::ranges::lower_bound(*containers_that_were_read, container.size_of_the_text_from_its_start,
                                     std::ranges::greater{}, &container_of_a_text::size_of_the_text);
        if (place == containers_that_were_read->end()) [[unlikely]]
            return;
        place->size_of_the_rest = text.remaining().size();
        if (container.kind == container_of_the_text::array)
            place->argument = container.count_of_items;
        else if (container.kind == container_of_the_text::map)
            place->argument = container.count_of_items / 2;
    }
    std::size_t reserve_the_initial_byte()
    {
        const std::size_t place = message.size();
        message.put(std::array{B{}});
        return place;
    }
    std::span<std::byte> bytes_from(std::size_t place) noexcept
    {
        return std::as_writable_bytes(message.written().subspan(place));
    }
    std::span<std::byte> content_behind(std::size_t place) noexcept
    {
        return bytes_from(place).subspan(rfc8949::size_of_initial_byte);
    }
    void put_the_head_at(std::size_t place, major_type major, std::uint64_t argument)
    {
        const shortest_head head = head_in_shortest_form(major, argument);
        bytes_from(place).front() = head.used().front();
        message.insert_at(place + rfc8949::size_of_initial_byte,
                          std::span<const std::byte>{head.used()}.subspan(rfc8949::size_of_initial_byte));
    }
    void put_the_head_of_the_container_at(std::size_t place, major_type major, std::uint64_t argument)
    {
        if (writes_a_message()) {
            put_the_head_at(place, major, argument);
        } else {
            message.shrink_to(place);
            keep({.major = major, .information = 0, .argument = argument});
        }
    }
    void put_the_head_of_the_string_at(std::size_t place, major_type major)
    {
        const std::size_t size = content_behind(place).size();
        if (stands_behind_a_prefix()) {
            message.erase_at(place);
            note_the_item_behind_the_prefix(major);
        } else if (writes_a_message()) {
            put_the_head_at(place, major, size);
        } else if (keeps_what_stands_here()) {
            place_of_the_content = place + rfc8949::size_of_initial_byte;
            keep({.major = major, .information = 0, .argument = size});
        } else {
            message.shrink_to(place);
        }
    }

    bool takes_a_scalar_or_opens_a_container()
    {
        if (text.is_at_the_end()) [[unlikely]]
            return false;
        const char first = text.remaining().front();
        switch (first) {
        case '"': {
            const std::size_t place = reserve_the_initial_byte();
            if (!takes_a_quoted_string()) [[unlikely]]
                return false;
            put_the_head_of_the_string_at(place, major_type::text_string);
            return takes_an_encoding_indicator();
        }
        case '\'': {
            const std::size_t place = reserve_the_initial_byte();
            if (!takes_a_quoted_string()) [[unlikely]]
                return false;
            put_the_head_of_the_string_at(place, major_type::byte_string);
            return takes_an_encoding_indicator();
        }
        case '`': {
            const std::size_t place = reserve_the_initial_byte();
            if (!takes_a_raw_string()) [[unlikely]]
                return false;
            put_the_head_of_the_string_at(place, major_type::text_string);
            return takes_an_encoding_indicator();
        }
        case '[':
            return opens("[", container_of_the_text::array, text.remaining()) &&
                   takes_the_encoding_indicator_of_a_container();
        case '{':
            return opens("{", container_of_the_text::map, text.remaining()) &&
                   takes_the_encoding_indicator_of_a_container();
        case '<':
            return opens("<<", container_of_the_text::sequence, text.remaining());
        default:
            return is_a_lowercase_letter(first) || is_an_uppercase_letter(first) ? takes_a_word()
                                                                                 : takes_a_number();
        }
    }

    bool opens(std::string_view token, container_of_the_text kind, std::string_view text_at_its_start)
    {
        if (count_of_open_containers == greatest_count_of_containers) [[unlikely]]
            return fails_with(errc::nested_too_deep);
        if (!text.takes(token)) [[unlikely]]
            return false;
        const std::size_t place =
            kind == container_of_the_text::tag ? message.size() : reserve_the_initial_byte();
        if (stands_behind_a_prefix() && kind <= container_of_the_text::map)
            innermost().items = items_behind_a_prefix::no_strings;
        if (kind == container_of_the_text::array || kind == container_of_the_text::map)
            note_the_container_that_opens(
                text_at_its_start.size(),
                kind == container_of_the_text::array ? major_type::array : major_type::map, 0);
        ++count_of_open_containers;
        innermost() = {kind, text_at_its_start.size(), place, 0, items_behind_a_prefix::none};
        count_of_open_sequences += kind == container_of_the_text::sequence ? 1 : 0;
        return true;
    }

    bool takes_what_stands_behind_an_item(bool &is_before_an_item)
    {
        const open_container_of_the_text &container = innermost();
        const std::size_t size_before = text.remaining().size();
        if (!takes_the_blank_space()) [[unlikely]]
            return false;
        if (container.kind == container_of_the_text::tag)
            return is_at_the_end_of_the_innermost() && closes_the_innermost();
        if (container.kind == container_of_the_text::map && container.count_of_items % 2 != 0) {
            is_before_an_item = true;
            return text.takes(':') && takes_the_blank_space();
        }
        if (text.takes(',') && !takes_the_blank_space()) [[unlikely]]
            return false;
        if (is_at_the_end_of_the_innermost())
            return closes_the_innermost();
        is_before_an_item = true;
        return text.remaining().size() != size_before;
    }

    bool closes_the_innermost()
    {
        const open_container_of_the_text container = innermost();
        --count_of_open_containers;
        if (!text.takes(token_that_closes(container.kind))) [[unlikely]]
            return false;
        if (container.kind <= container_of_the_text::tag)
            note_the_end_of(container);
        switch (container.kind) {
        case container_of_the_text::array:
            put_the_head_of_the_container_at(container.place_in_the_message, major_type::array,
                                             container.count_of_items);
            return true;
        case container_of_the_text::map:
            put_the_head_of_the_container_at(container.place_in_the_message, major_type::map,
                                             container.count_of_items / 2);
            return true;
        case container_of_the_text::tag:
            return true;
        case container_of_the_text::sequence:
            --count_of_open_sequences;
            put_the_head_of_the_string_at(container.place_in_the_message, major_type::byte_string);
            return takes_an_encoding_indicator();
        case container_of_the_text::b1:
        case container_of_the_text::t1:
        case container_of_the_text::h:
        case container_of_the_text::b64:
        case container_of_the_text::floating:
        case container_of_the_text::dt:
        case container_of_the_text::tagged_dt:
        case container_of_the_text::ip:
        case container_of_the_text::tagged_ip:
            break;
        }
        const std::string_view text_at_its_start =
            behind_the_first(whole_text.size() - container.size_of_the_text_from_its_start, whole_text);
        const bool is_a_text = container.items == items_behind_a_prefix::strings_from_a_text_string;
        const bool takes_any_count =
            container.kind == container_of_the_text::b1 || container.kind == container_of_the_text::t1;
        if (!(takes_any_count || container.count_of_items == 1) ||
            container.items == items_behind_a_prefix::no_strings) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        return applies_the_prefix(container.kind, is_a_text, container.place_in_the_message,
                                  text_at_its_start) &&
               takes_an_encoding_indicator();
    }

    bool applies_the_prefix(container_of_the_text kind, bool is_a_text, std::size_t place,
                            std::string_view text_at_its_start)
    {
        switch (kind) {
        case container_of_the_text::t1:
            if (!the_content_is_utf8_behind(place)) [[unlikely]]
                return fails_at(text_at_its_start, errc::invalid_utf8);
            put_the_head_of_the_string_at(place, major_type::text_string);
            return true;
        case container_of_the_text::b1:
            break;
        case container_of_the_text::h:
            if (!is_a_text || !the_digits_of_base_16_become_bytes_behind(place)) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            break;
        case container_of_the_text::b64:
            if (!is_a_text || !the_digits_of_base_64_become_bytes_behind(place)) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            break;
        case container_of_the_text::floating: {
            if (is_a_text && !the_digits_of_base_16_become_bytes_behind(place)) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            const std::size_t size = content_behind(place).size();
            if (size != sizeof(std::uint16_t) && size != sizeof(std::uint32_t) &&
                size != sizeof(std::uint64_t)) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            const unsigned information = unsigned{rfc8949::least_information_with_following_bytes} +
                                         static_cast<unsigned>(std::countr_zero(size));
            if (writes_a_message() && !stands_behind_a_prefix()) {
                bytes_from(place).front() =
                    static_cast<std::byte>(initial_byte_of(major_type::simple_or_float, information));
                return true;
            }
            std::uint64_t bits = 0;
            for (const std::byte octet : content_behind(place))
                bits = (bits << rfc8949::bits_of_a_byte) | to_uint8(octet);
            message.shrink_to(place);
            if (stands_behind_a_prefix())
                note_the_item_behind_the_prefix(major_type::simple_or_float);
            else
                keep({.major = major_type::simple_or_float,
                      .information = static_cast<std::uint8_t>(information),
                      .argument = bits});
            return true;
        }
        case container_of_the_text::dt:
        case container_of_the_text::tagged_dt:
            return the_date_time_becomes_a_number_at(place, kind == container_of_the_text::tagged_dt,
                                                     text_at_its_start);
        case container_of_the_text::ip:
        case container_of_the_text::tagged_ip:
            return the_ip_address_becomes_bytes_at(place, kind == container_of_the_text::tagged_ip,
                                                   text_at_its_start);
        case container_of_the_text::array:
        case container_of_the_text::map:
        case container_of_the_text::tag:
        case container_of_the_text::sequence:
            return false;
        }
        put_the_head_of_the_string_at(place, major_type::byte_string);
        return true;
    }

    bool the_date_time_becomes_a_number_at(std::size_t place, bool has_a_tag,
                                           std::string_view text_at_its_start)
    {
        const std::optional<epoch_based_time> time = epoch_based_time_of(content_as_characters_behind(place));
        if (!time) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        head number = head_of_the_integer(time->seconds);
        if (!time->digits_of_the_fraction.empty()) {
            double with_the_fraction = 0;
            if (number_of_the_digits(decimal_number_of(*time), with_the_fraction) != std::errc{}) [[unlikely]]
                return fails_at(text_at_its_start, errc::result_out_of_range);
            number = head_of_the_number(with_the_fraction);
        }
        message.shrink_to(place);
        if (has_a_tag)
            append(head_of_the_tag(tag_of_an_epoch_based_time));
        append(number);
        return true;
    }

    bool the_ip_address_becomes_bytes_at(std::size_t place, bool has_a_tag,
                                         std::string_view text_at_its_start)
    {
        const std::string_view content = content_as_characters_behind(place);
        const bool has_a_prefix = content.contains('/');
        ip_network network;
        const decode_result found = from_chars(content, network);
        if (!found || found.offset != content.size()) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        message.shrink_to(place);
        if (has_a_tag)
            append(head_of_the_tag(tag_of_the_address(network.address())));
        if (has_a_prefix) {
            append(head{.major = major_type::array, .information = 0, .argument = items_of_a_prefix});
            append(head_of_the_integer(network.prefix_length()));
        }
        const std::span<const std::byte> octets =
            has_a_prefix ? octets_of_the_prefix(network) : network.address().octets();
        const std::size_t place_of_the_octets = reserve_the_initial_byte();
        append(octets);
        put_the_head_of_the_string_at(place_of_the_octets, major_type::byte_string);
        return true;
    }

    bool the_content_is_utf8_behind(std::size_t place) noexcept
    {
        std::span<const std::byte> content = content_behind(place);
        while (!content.empty()) {
            const std::size_t count = first_character_of(content).count_of_octets;
            if (count == 0) [[unlikely]]
                return false;
            content = content.subspan(count);
        }
        return true;
    }

    std::string_view content_as_characters_behind(std::size_t place) noexcept
    {
        return std::string_view{view_as<char>(std::span<const std::byte>{content_behind(place)})};
    }

    bool the_digits_of_base_16_become_bytes_behind(std::size_t place)
    {
        characters_of_the_notation digits{content_as_characters_behind(place)};
        std::span<std::byte> room = content_behind(place);
        for (;;) {
            if (!digits.takes_the_blank_space(blank_of_h)) [[unlikely]]
                return false;
            if (digits.is_at_the_end())
                break;
            std::array<char, hexadecimal_digits_of_a_byte> digits_of_the_byte{};
            for (char &digit : digits_of_the_byte) {
                if (!digits.takes_the_blank_space(blank_of_h) || digits.is_at_the_end() ||
                    !is_a_hexadecimal_digit(digits.remaining().front())) [[unlikely]]
                    return false;
                digit = digits.take(1).front();
            }
            std::uint8_t value = 0;
            if (number_of_the_digits(std::string_view{digits_of_the_byte}, value, base_sixteen) !=
                std::errc{}) [[unlikely]]
                return false;
            room.front() = std::byte{value};
            room = room.subspan(1);
        }
        message.shrink_to(message.size() - room.size());
        return true;
    }

    bool the_digits_of_base_64_become_bytes_behind(std::size_t place)
    {
        characters_of_the_notation digits{content_as_characters_behind(place)};
        std::span<std::byte> room = content_behind(place);
        std::size_t count_of_digits = 0;
        unsigned bits = 0;
        unsigned count_of_bits = 0;
        for (;;) {
            if (!digits.takes_the_blank_space(blank_of_b64)) [[unlikely]]
                return false;
            if (digits.is_at_the_end() || digits.is_at('='))
                break;
            const std::uint8_t value = value_of_the_digit_of_base_64(digits.take(1).front());
            if (value == no_digit_of_base_64) [[unlikely]]
                return false;
            bits = (bits << bits_of_a_digit_of_base_64) | value;
            count_of_bits += bits_of_a_digit_of_base_64;
            ++count_of_digits;
            if (count_of_bits >= rfc8949::bits_of_a_byte) {
                count_of_bits -= rfc8949::bits_of_a_byte;
                room.front() = static_cast<std::byte>(bits >> count_of_bits);
                room = room.subspan(1);
                bits &= (1U << count_of_bits) - 1;
            }
        }
        const std::size_t digits_of_the_last_group = count_of_digits % digits_of_a_group_of_base_64;
        if (digits_of_the_last_group == 1 || bits != 0) [[unlikely]]
            return false;
        if (digits.is_at('=')) {
            if (digits_of_the_last_group == 0) [[unlikely]]
                return false;
            for (std::size_t count = digits_of_the_last_group; count < digits_of_a_group_of_base_64; ++count)
                if (!digits.takes('=') || !digits.takes_the_blank_space(blank_of_b64)) [[unlikely]]
                    return false;
            if (!digits.is_at_the_end()) [[unlikely]]
                return false;
        }
        message.shrink_to(message.size() - room.size());
        return true;
    }

    bool takes_a_word()
    {
        const std::string_view text_at_its_start = text.remaining();
        const std::string_view word = text.take_while(is_a_character_of_a_word);
        if (word == "true")
            return appends_the_simple_value(rfc8949::information_of_true);
        if (word == "false")
            return appends_the_simple_value(rfc8949::information_of_false);
        if (word == "null")
            return appends_the_simple_value(rfc8949::information_of_null);
        if (word == "undefined")
            return appends_the_simple_value(rfc8949::information_of_undefined);
        if (word == "simple")
            return takes_the_number_of_a_simple_value();
        if (word == "Infinity")
            return appends_the_floating_point_number(std::numeric_limits<double>::infinity());
        if (word == "NaN")
            return appends_the_floating_point_number(std::numeric_limits<double>::quiet_NaN());
        const std::optional<container_of_the_text> kind = container_of_the_prefix(word);
        if (!kind) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        if (text.is_at('<'))
            return opens("<<", *kind, text_at_its_start);
        const std::size_t place = reserve_the_initial_byte();
        const bool is_a_string = text.is_at('\'')  ? takes_a_quoted_string()
                                 : text.is_at('`') ? takes_a_raw_string()
                                                   : false;
        return is_a_string && applies_the_prefix(*kind, true, place, text_at_its_start) &&
               takes_an_encoding_indicator();
    }

    bool appends_the_simple_value(std::uint8_t number)
    {
        append(head_of_the_simple_value(number));
        return true;
    }

    bool takes_the_number_of_a_simple_value()
    {
        if (!text.takes('(') || !takes_the_blank_space()) [[unlikely]]
            return false;
        const std::string_view text_at_the_number = text.remaining();
        const std::string_view digits = text.take_while(is_a_decimal_digit);
        std::uint8_t number = 0;
        if (digits.empty()) [[unlikely]]
            return false;
        const bool is_reserved = (digits.starts_with('0') && digits.size() > 1) ||
                                 number_of_the_digits(digits, number, base_ten) != std::errc{} ||
                                 (number >= rfc8949::least_information_with_following_bytes &&
                                  number < rfc8949::least_simple_value_in_a_following_byte);
        if (is_reserved) [[unlikely]]
            return fails_at(text_at_the_number, errc::not_valid_edn);
        return takes_the_blank_space() && text.takes(')') && appends_the_simple_value(number);
    }

    bool takes_a_number()
    {
        const std::string_view text_at_its_start = text.remaining();
        const bool is_negative = text.takes('-');
        if (is_negative && text.takes("Infinity"))
            return appends_the_floating_point_number(-std::numeric_limits<double>::infinity());
        if (text.takes("0x") || text.takes("0X"))
            return takes_the_digits_of_a_number(text_at_its_start, is_negative, base_sixteen, "pP");
        if (text.takes("0o") || text.takes("0O"))
            return takes_the_digits_of_a_number(text_at_its_start, is_negative, base_eight, {});
        if (text.takes("0b") || text.takes("0B"))
            return takes_the_digits_of_a_number(text_at_its_start, is_negative, base_two, {});
        return takes_the_digits_of_a_number(text_at_its_start, is_negative, base_ten, "eE");
    }

    bool takes_the_digits_of_a_number(std::string_view text_at_its_start, bool is_negative, int base,
                                      std::string_view letters_of_the_exponent)
    {
        const std::string_view text_at_the_digits = text.remaining();
        const auto is_a_digit = [base](char c) { return is_a_digit_of(base, c); };
        const std::string_view whole_digits = text.take_while(is_a_digit);
        if (base == base_ten && whole_digits.size() > 1 && whole_digits.starts_with('0')) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        const bool has_a_point = !letters_of_the_exponent.empty() && text.takes('.');
        const std::string_view digits_behind_the_point =
            has_a_point ? text.take_while(is_a_digit) : std::string_view{};
        if (whole_digits.empty() && digits_behind_the_point.empty()) [[unlikely]]
            return false;
        const bool has_an_exponent =
            !text.is_at_the_end() && letters_of_the_exponent.contains(text.remaining().front());
        if (has_an_exponent) {
            text.take(1);
            if (!text.takes('-'))
                text.takes('+');
            if (text.take_while(is_a_decimal_digit).empty()) [[unlikely]]
                return false;
        }
        if (!has_a_point && !has_an_exponent) {
            const bool can_be_the_number_of_a_tag = base == base_ten && !is_negative;
            return takes_an_encoding_indicator() &&
                   (can_be_the_number_of_a_tag && text.is_at('(')
                        ? opens_the_tag(whole_digits, text_at_its_start)
                        : appends_the_integer(whole_digits, is_negative, base, text_at_its_start));
        }
        if (base == base_sixteen && !has_an_exponent) [[unlikely]]
            return false;
        const std::string_view number{text_at_the_digits.begin(), text.remaining().begin()};
        double magnitude = 0;
        if (number_of_the_digits(number, magnitude,
                                 base == base_sixteen ? std::chars_format::hex
                                                      : std::chars_format::general) != std::errc{})
            [[unlikely]]
            return fails_at(text_at_its_start, errc::result_out_of_range);
        return appends_the_floating_point_number(is_negative ? -magnitude : magnitude);
    }

    bool opens_the_tag(std::string_view digits, std::string_view text_at_its_start)
    {
        std::uint64_t number = 0;
        if (number_of_the_digits(digits, number, base_ten) != std::errc{}) [[unlikely]]
            return fails_at(text_at_its_start, errc::result_out_of_range);
        append(head_of_the_tag(number));
        note_the_container_that_opens(text_at_its_start.size(), major_type::tag, number);
        return opens("(", container_of_the_text::tag, text_at_its_start);
    }

    bool appends_the_floating_point_number(double number)
    {
        append(head_of_the_number(number));
        return takes_an_encoding_indicator();
    }

    bool appends_the_integer(std::string_view digits, bool is_negative, int base,
                             std::string_view text_at_its_start)
    {
        std::uint64_t magnitude = 0;
        if (number_of_the_digits(digits, magnitude, base) == std::errc{}) [[likely]] {
            const bool is_below_zero = is_negative && magnitude != 0;
            append(head{.major = is_below_zero ? major_type::negative_integer : major_type::unsigned_integer,
                        .information = 0,
                        .argument = is_below_zero ? magnitude - 1 : magnitude});
            return true;
        }
        return the_integer_above_64_bits_is_appended(digits, is_negative, base) ||
               fails_at(text_at_its_start, errc::result_out_of_range);
    }

    struct sink_of_a_bignum {
        reader_of_the_notation &reader;
        std::optional<std::size_t> place_of_the_string;

        void put_head(const shortest_head &encoded)
        {
            const head found = head_of(encoded);
            if (found.major == major_type::byte_string)
                place_of_the_string = reader.reserve_the_initial_byte();
            else
                reader.append(found);
        }
        template <std::ranges::contiguous_range R> void put(const R &bytes)
        {
            reader.append(std::span<const std::ranges::range_value_t<R>>{bytes});
        }
        void finish()
        {
            if (place_of_the_string)
                reader.put_the_head_of_the_string_at(*place_of_the_string, major_type::byte_string);
        }
    };

#if defined(WITH_GMP)
    bool the_integer_above_64_bits_is_appended(std::string_view digits, bool is_negative, int base)
    {
        mpz_class number;
        if (number.set_str(std::string{digits}, base) != 0) [[unlikely]]
            return false;
        if (is_negative)
            mpz_neg(number.get_mpz_t(), number.get_mpz_t());
        sink_of_a_bignum sink{*this, std::nullopt};
        detail::append(sink, number);
        sink.finish();
        return true;
    }
#elif defined(__SIZEOF_INT128__)
    bool the_integer_above_64_bits_is_appended(std::string_view digits, bool is_negative, int base)
    {
        const auto base_of_the_digits = static_cast<unsigned>(base);
        unsigned_integer_of_128_bits magnitude = 0;
        for (characters_to_read digits_left{digits}; !digits_left.is_at_the_end();) {
            unsigned value = 0;
            if (number_of_the_digits(digits_left.take(1), value, base) != std::errc{} ||
                magnitude > (~unsigned_integer_of_128_bits{0} - value) / base_of_the_digits) [[unlikely]]
                return false;
            magnitude = magnitude * base_of_the_digits + value;
        }
        sink_of_a_bignum sink{*this, std::nullopt};
        append_the_number_and_its_sign(sink, is_negative ? magnitude - 1 : magnitude, is_negative);
        sink.finish();
        return true;
    }
#else
    bool the_integer_above_64_bits_is_appended(std::string_view, bool, int) noexcept { return false; }
#endif

    bool takes_the_usual_items(bool starts_before_an_item) noexcept
    {
        const std::span<B> all = message.written_and_room();
        const place_of_the_reader<B> end = behind_the_usual_items<B>(
            whole_text, all, containers,
            {text.remaining(), message.room(), count_of_open_containers, starts_before_an_item,
             before_the_next, size_behind_the_whole_items, ends_behind_an_item});
        text = characters_of_the_notation{end.rest};
        message.shrink_to(all.size() - end.room.size());
        count_of_open_containers = end.depth;
        before_the_next = end.before_the_next;
        size_behind_the_whole_items = end.size_behind_the_whole_items;
        return end.is_before_an_item;
    }

    bool takes_a_quoted_string()
    {
        const char quote = text.take(1).front();
        for (;;) {
            const plain_characters plain = plain_characters_at_the_start_of(text.remaining(), quote);
            const std::string_view characters = text.take(plain.count);
            if (plain.can_hold_characters_of_several_octets() && !holds_only_characters_of_utf8(characters))
                [[unlikely]]
                return fails_at_the_first_character_that_is_none(characters);
            append(characters);
            if (text.takes(quote))
                return true;
            if (text.takes('\r'))
                continue;
            if (text.takes('\n')) {
                append("\n");
                continue;
            }
            if (!text.is_at('\\') || !takes_an_escape(quote)) [[unlikely]]
                return false;
        }
    }

    bool fails_at_the_first_character_that_is_none(std::string_view characters) noexcept
    {
        text = characters_of_the_notation{{characters.begin(), whole_text.end()}};
        while (!text.take_the_character_of_several_octets().empty()) {
        }
        return false;
    }

    bool takes_an_escape(char quote)
    {
        const std::string_view text_at_its_start = text.remaining();
        const std::optional<char32_t> character = text.take_the_number_of_an_escape(
            {.quote = quote, .has_a_slash = quote == '"', .has_a_number_in_braces = true});
        if (!character && text.is_at_the_end()) [[unlikely]]
            return false;
        const bool is_refused =
            !character || !is_a_unicode_scalar_value(*character) ||
            (quote == '\'' && text_at_its_start.starts_with("\\u") &&
             *character >= first_printable_character && *character <= last_printable_character);
        if (is_refused) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        const octets_of_a_character octets = octets_of(*character);
        message.put(octets.used());
        return true;
    }

    bool takes_a_raw_string()
    {
        const std::string_view text_at_its_start = text.remaining();
        const auto is_a_backquote = [](char c) { return c == '`'; };
        const std::size_t width = text.take_while(is_a_backquote).size();
        if (width > greatest_count_of_backquotes) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        const std::string_view text_at_the_content = text.remaining();
        std::string_view content;
        for (std::size_t width_here = 0; width_here != width;) {
            if (!text.takes_the_characters_before('`', "\n\r")) [[unlikely]]
                return false;
            content = std::string_view{text_at_the_content.begin(), text.remaining().begin()};
            width_here = text.take_while(is_a_backquote).size();
            if (width_here > width) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
        }
        append_the_raw_content(content);
        return true;
    }

    void append_the_raw_content(std::string_view content)
    {
        const std::size_t place = message.size();
        for (const auto part : content | std::views::split('\r'))
            append(std::string_view{part});
        const std::span<std::byte> written = bytes_from(place);
        if (written.empty())
            return;
        const bool starts_with_a_newline = to_uint8(written.front()) == '\n';
        const bool stands_between_spaces =
            written.size() > 1 && to_uint8(written.front()) == ' ' && to_uint8(written.back()) == ' ';
        if (stands_between_spaces)
            message.shrink_to(message.size() - 1);
        if (starts_with_a_newline || stands_between_spaces)
            message.erase_at(place);
    }

    bool takes_an_encoding_indicator() noexcept
    {
        const std::string_view text_at_its_start = text.remaining();
        if (!text.takes('_'))
            return true;
        if (text.is_at_the_end()) [[unlikely]]
            return false;
        return takes_the_width_of_an_encoding_indicator() || fails_at(text_at_its_start, errc::not_valid_edn);
    }
    bool takes_the_width_of_an_encoding_indicator() noexcept
    {
        constexpr std::string_view widths = "i0123";
        const std::string_view name =
            text.take_while([](char c) { return c == '_' || (is_a_character_of_a_word(c) && c != '-'); });
        return name.size() == 1 && widths.contains(name.front());
    }
    bool takes_the_encoding_indicator_of_a_container() noexcept
    {
        const std::string_view text_at_its_start = text.remaining();
        if (!text.takes('_'))
            return true;
        const std::string_view text_at_the_width = text.remaining();
        if (!takes_the_width_of_an_encoding_indicator() &&
            text.remaining().size() != text_at_the_width.size()) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        const std::size_t size_before = text.remaining().size();
        return takes_the_blank_space() &&
               (is_at_the_end_of_the_innermost() || text.remaining().size() != size_before);
    }

    message_with_room<B> message;
    characters_of_the_notation text;
    std::string_view whole_text;
    separator_of_the_items before_the_next;
    std::size_t size_behind_the_whole_items;
    bool ends_behind_an_item = false;
    errc reason{};
    std::size_t count_of_open_containers = 0;
    room_for_the_open_containers containers;
    output_of_the_notation output = output_of_the_notation::is_a_message;
    std::size_t greatest_count_of_containers = greatest_count_of_open_containers;
    std::size_t count_of_open_sequences = 0;
    heads_of_an_item *heads_of_the_item = nullptr;
    containers_of_a_text *containers_that_were_read = nullptr;
    std::size_t place_of_the_content = 0;
};

template <byte_of_a_message B>
decode_result append_the_items_of_the_text(std::vector<B> &message, std::string_view text)
{
    if (the_two_overlap(text, view_as<char>(std::span<const B>{message}))) [[unlikely]]
        throw_invalid_argument("cbor: parse_edn does not read a text that stands in its own message");
    size_that_comes_back_after_a_throw<std::vector<B>> guard{message};
    open_containers_of_the_text containers;
    reader_of_the_notation reader{message, text, separator_of_the_items::is_complete, containers};
    if (!reader.reads_the_sequence()) [[unlikely]]
        return {reader.offset(), reader.error()};
    guard.size = reader.size_of_the_message();
    return {text.size(), errc{}};
}

template <byte_of_a_message B>
end_of_the_items append_the_items_up_to_a_fault(std::vector<B> &message, std::string_view text,
                                                separator_of_the_items before)
{
    size_that_comes_back_after_a_throw<std::vector<B>> guard{message};
    open_containers_of_the_text containers;
    reader_of_the_notation reader{message, text, before, containers};
    const errc error = reader.reads_the_sequence() ? errc{} : reader.error();
    guard.size = reader.size_of_the_message_behind_the_whole_items();
    return {{reader.offset(), error}, reader.separator_before_the_next()};
}

template <byte_of_a_message B>
std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<B> &message,
                                                                  std::string_view text)
{
    size_that_comes_back_after_a_throw<std::vector<B>> guard{message};
    open_containers_of_the_text containers;
    reader_of_the_notation reader{message, text, separator_of_the_items::is_complete, containers,
                                  growth_for_one_item};
    const std::optional<place_of_an_item> place = reader.reads_the_first_item();
    if (place) [[likely]]
        guard.size = reader.size_of_the_message();
    return place;
}

std::string_view behind_the_comments_of(std::string_view text) noexcept
{
    characters_of_the_notation characters{text};
    return characters.takes_the_blank_space(blank_of_the_notation) ? characters.remaining()
                                                                   : std::string_view{};
}

std::string_view behind_a_usual_scalar(std::string_view text, head &found) noexcept
{
    if (text.empty()) [[unlikely]]
        return {};
    if (text.front() > '9')
        return behind_a_word(text, end_of_a_text::ends_an_item, found);
    return behind_a_number(
        text, end_of_a_text::ends_an_item,
        [&found](major_type major, std::uint64_t argument) __attribute__((always_inline)) {
            found.major = major;
            found.argument = argument;
        },
        [&found](double number) __attribute__((always_inline)) {
            found = {major_type::simple_or_float, rfc8949::information_of_double_precision,
                     std::bit_cast<std::uint64_t>(number)};
        });
}

string_at_the_start string_at_the_start_of(std::string_view text) noexcept
{
    if (!text.starts_with('"')) [[unlikely]]
        return {};
    const std::string_view content_and_rest = behind_the_first(1, text);
    plain_characters content{0, 0};
    if (content_and_rest.size() > size_of_a_block) [[likely]]
        content.count =
            count_of_plain_characters_in(std::span<const char>{content_and_rest}.first<size_of_a_block>());
    if (!behind_the_first(content.count, content_and_rest).starts_with('"')) {
        const plain_characters more =
            plain_characters_at_the_start_of(behind_the_first(content.count, content_and_rest), '"');
        content = {content.count + more.count, more.high_bits};
    }
    const std::string_view behind = behind_the_first(content.count, content_and_rest);
    if (!behind.starts_with('"')) [[unlikely]]
        return {};
    const std::string_view rest = behind_the_first(1, behind);
    if (rest.starts_with('_') ||
        (content.can_hold_characters_of_several_octets() &&
         !ends_in_utf8(std::span<const char>{text}.first(content.count + 2), content.count + 1))) [[unlikely]]
        return {};
    return {content.count, true};
}

std::string_view behind_the_bracket_that_opens(std::string_view text, major_type major) noexcept
{
    const std::size_t place_of_the_bracket = major == major_type::tag ? text.find('(') : 0;
    characters_of_the_notation behind{behind_the_first(place_of_the_bracket + 1, text)};
    if (behind.takes('_'))
        behind.take_while(is_a_character_of_a_word);
    return behind_the_blank_space_of(behind.remaining());
}

string_with_escapes string_with_escapes_at_the_start_of(std::string_view text, std::vector<char> &room)
{
    if (!text.starts_with('"'))
        return {};
    if (room.size() < room_for_a_usual_string_with_escapes)
        room.resize(room_for_a_usual_string_with_escapes);
    const auto [rest, room_left, is_read] =
        reader_of_the_usual_items<char>::behind_the_content_of_a_string_with_escapes(text, text, room);
    if (!is_read) [[unlikely]]
        return {};
    return {std::span<const char>{room}.first(room.size() - room_left.size()), rest, true};
}

bool reads_a_date_time_of_whole_seconds(std::string_view text, item_of_a_text &item) noexcept
{
    characters_to_read characters{text};
    const bool has_a_tag = characters.takes("DT'");
    if (!has_a_tag && !characters.takes("dt'"))
        return false;
    const std::optional<date_time_in_a_text> time = take_the_date_time(characters, date_time_of_rfc3339);
    if (!time || !time->digits_of_the_fraction.empty() || !characters.takes('\'') || characters.is_at('_'))
        return false;
    const head number = head_of_the_integer(time->instant().time_since_epoch().count());
    if (has_a_tag)
        item.heads = {{head{major_type::tag, 0, tag_of_an_epoch_based_time}, number}, 2};
    else
        item.heads = {{number}, 1};
    item.size_of_the_rest = characters.remaining().size();
    return true;
}

bool reads_an_ip_address(std::string_view text, std::vector<char> &room, item_of_a_text &item)
{
    characters_to_read characters{text};
    const bool has_a_tag = characters.takes("IP'");
    if (!has_a_tag && !characters.takes("ip'"))
        return false;
    const std::string_view text_at_the_address = characters.remaining();
    const std::optional<ip_network> network = take_the_ip_network(characters);
    const std::string_view address{text_at_the_address.begin(), characters.remaining().begin()};
    if (!network || !characters.takes('\'') || characters.is_at('_'))
        return false;
    const bool has_a_prefix = address.contains('/');
    const std::span<const char> octets =
        view_as<char>(has_a_prefix ? octets_of_the_prefix(*network) : network->address().octets());
    room.assign(octets.begin(), octets.end());
    item.content = room;
    const auto put = [&heads = item.heads](const head &found) {
        element_at(heads.heads, heads.count) = found;
        ++heads.count;
    };
    if (has_a_tag)
        put(head_of_the_tag(tag_of_the_address(network->address())));
    if (has_a_prefix) {
        put({.major = major_type::array, .information = 0, .argument = items_of_a_prefix});
        put(head_of_the_integer(network->prefix_length()));
    }
    put({.major = major_type::byte_string, .information = 0, .argument = octets.size()});
    item.size_of_the_rest = characters.remaining().size();
    return true;
}

constexpr bool is_at_a_container(std::string_view text) noexcept
{
    if (text.starts_with('[') || text.starts_with('{'))
        return true;
    characters_to_read characters{text};
    return !text.empty() && is_a_decimal_digit(text.front()) &&
           !characters.take_while(is_a_character_of_a_word).empty() && characters.is_at('(');
}

std::optional<item_of_a_text> item_at_the_start_of(std::string_view text, std::size_t containers_around_it,
                                                   memory_of_a_read &memory)
{
    std::vector<char> &room = memory.room_for_a_string;
    item_of_a_text item;
    item.size_of_the_text = text.size();
    if (memory.containers_of_a_valid_text) {
        if (const container_of_a_text *const container =
                container_that_starts_at(text.size(), *memory.containers_of_a_valid_text)) {
            item.heads = {
                {head{.major = container->major, .information = 0, .argument = container->argument}}, 1};
            item.size_of_the_rest = container->size_of_the_rest;
            item.size_of_the_text_inside = behind_the_bracket_that_opens(text, container->major).size();
            return item;
        }
    }
    head scalar{};
    if (const std::string_view rest = behind_a_usual_scalar(text, scalar); rest.data() != nullptr) {
        item.heads.heads.front() = scalar;
        item.heads.count = 1;
        item.size_of_the_rest = rest.size();
        return item;
    }
    const string_at_the_start string = string_at_the_start_of(text);
    if (string.is_read) {
        const std::string_view content_and_rest = behind_the_first(1, text);
        item.content = std::span<const char>{content_and_rest}.first(string.size_of_the_content);
        item.heads.heads.front() = {
            .major = major_type::text_string, .information = 0, .argument = string.size_of_the_content};
        item.heads.count = 1;
        item.size_of_the_rest = content_and_rest.size() - string.size_of_the_content - 1;
        return item;
    }
    if (const string_with_escapes escaped = string_with_escapes_at_the_start_of(text, room);
        escaped.is_read) {
        item.content = escaped.content;
        item.heads.heads.front() = {
            .major = major_type::text_string, .information = 0, .argument = escaped.content.size()};
        item.heads.count = 1;
        item.size_of_the_rest = escaped.rest.size();
        return item;
    }
    if (reads_a_date_time_of_whole_seconds(text, item) || reads_an_ip_address(text, room, item))
        return item;
    const std::string_view text_to_read =
        is_at_a_container(text) ? text.substr(0, greatest_size_of_a_container_that_is_read_again) : text;
    open_containers_of_the_text containers;
    reader_of_the_notation<char> reader{room, text_to_read, containers, item.heads, containers_around_it};
    if (!reader.reads_the_item_that_starts_here()) [[unlikely]]
        return std::nullopt;
    item.content = reader.content_of_the_string();
    item.size_of_the_rest = text.size() - reader.offset();
    const major_type major = item.heads.heads.front().major;
    if (item.heads.count == 1 &&
        (major == major_type::array || major == major_type::map || major == major_type::tag))
        item.size_of_the_text_inside = behind_the_bracket_that_opens(text, major).size();
    return item;
}

first_place_of_a_text place_of_the_first_item_of(std::string_view text)
{
    std::vector<char> room;
    open_containers_of_the_text open;
    first_place_of_a_text found;
    reader_of_the_notation<char> reader{room, text, open, found.containers};
    found.place = reader.reads_the_first_item();
    return found;
}

result_of_a_text result_of_the_notation(std::string_view text)
{
    std::vector<char> room;
    open_containers_of_the_text open;
    result_of_a_text found{.result = {text.size(), errc{}}};
    reader_of_the_notation<char> reader{room, text, open, found.containers};
    if (!reader.reads_the_sequence()) [[unlikely]]
        found.result = {reader.offset(), reader.error()};
    return found;
}

std::optional<std::size_t> offset_behind_the_separator(std::string_view text, std::string_view rest) noexcept
{
    const std::optional<std::size_t> size = size_of_the_separator_at_the_start_of(rest);
    return size ? std::optional{text.size() - rest.size() + *size} : std::nullopt;
}

template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<std::byte> &,
                                                                           std::string_view);
template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<char> &,
                                                                           std::string_view);
template decode_result append_the_items_of_the_text(std::vector<std::byte> &, std::string_view);
template decode_result append_the_items_of_the_text(std::vector<char> &, std::string_view);
template end_of_the_items append_the_items_up_to_a_fault(std::vector<std::byte> &, std::string_view,
                                                         separator_of_the_items);
template end_of_the_items append_the_items_up_to_a_fault(std::vector<char> &, std::string_view,
                                                         separator_of_the_items);

} // namespace detail::edn

} // namespace cbor
