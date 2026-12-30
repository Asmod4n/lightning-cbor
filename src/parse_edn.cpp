// The message of cbor::parse_edn. The grammar is section 5 of the draft, and each function names its rules in
// the order of the draft. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29#section-5
#include "edn_common.hpp"
#include "edn_ip.hpp"
#include "edn_time.hpp"

#include <cbor/detail/bignum.hpp>
#include <cbor/detail/floating_point.hpp>
#include <cbor/detail/sink.hpp>
#include <cbor/detail/utf8.hpp>
#include <cbor/edn.hpp>
#if defined(WITH_GMP)
#include <cbor/gmp.hpp>
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <system_error>
#include <vector>

namespace cbor
{

namespace detail::edn
{

inline constexpr int base_two = 2;
inline constexpr int base_eight = 8;
inline constexpr int base_ten = 10;
inline constexpr int base_sixteen = 16;
inline constexpr std::size_t hexadecimal_digits_of_a_byte = 2;
inline constexpr unsigned bits_of_a_digit_of_base_64 = 6;
inline constexpr std::size_t digits_of_a_group_of_base_64 = 4;
inline constexpr std::size_t digits_of_an_escape = 4;
inline constexpr unsigned bits_of_a_low_surrogate = 10;
inline constexpr char32_t first_low_surrogate = 0xdc00;
inline constexpr char32_t first_character_of_two_surrogates = 0x10000;
inline constexpr char32_t first_printable_character = 0x20;
inline constexpr char32_t last_printable_character = 0x7e;
inline constexpr std::string_view alphabet_of_base_64 =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

constexpr bool is_a_decimal_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}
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
constexpr bool is_a_hexadecimal_digit(char c) noexcept
{
    return is_a_decimal_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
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
constexpr bool is_ascii(char c) noexcept
{
    return to_uint8(c) < rfc3629::tail_octet;
}
constexpr bool is_a_control_character(char c) noexcept
{
    return to_uint8(c) < first_printable_character;
}

template <class Number, class... Format>
std::errc number_of_the_digits(std::string_view digits, Number &number, Format... format) noexcept
{
    return std::from_chars(std::to_address(digits.begin()), std::to_address(digits.end()), number, format...)
        .ec;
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
    std::optional<unsigned> take_the_number_of(std::size_t count_of_digits) noexcept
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
    template <class Number> std::optional<Number> take_the_number_without_leading_zeros() noexcept
    {
        Number number = 0;
        const std::string_view digits = take_while(is_a_decimal_digit);
        if ((digits.starts_with('0') && digits.size() > 1) ||
            number_of_the_digits(digits, number, base_ten) != std::errc{}) [[unlikely]]
            return std::nullopt;
        return number;
    }
    constexpr std::string_view take_the_character_of_several_octets() noexcept
    {
        return take(first_character_of(std::span<const char>{rest}).count_of_octets);
    }

    constexpr bool takes_the_characters_before(char stop, std::string_view control_characters) noexcept
    {
        for (;;) {
            take_while([stop, control_characters](char c) {
                return c != stop && is_ascii(c) &&
                       (!is_a_control_character(c) || control_characters.contains(c));
            });
            if (rest.starts_with(stop))
                return true;
            if (rest.empty() || is_ascii(rest.front()) || take_the_character_of_several_octets().empty())
                [[unlikely]]
                return false;
        }
    }

    constexpr bool takes_the_blank_space(blank_space blank) noexcept
    {
        for (;;) {
            take_while([blank](char c) { return blank.characters.contains(c); });
            if (takes('#')) {
                if (!takes_the_characters_before('\n', blank.characters) &&
                    !(rest.empty() && blank.ends_a_comment_with_the_text)) [[unlikely]]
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

    std::string_view rest;
};

struct epoch_based_time {
    std::int64_t seconds;
    std::string_view digits_of_the_fraction;
};

inline std::optional<std::chrono::seconds> take_the_time_of_day(characters_to_read &text) noexcept
{
    constexpr std::size_t digits_of_a_field = 2;
    constexpr unsigned hours_of_a_day = 24;
    constexpr unsigned minutes_of_an_hour = 60;
    const std::optional<unsigned> hour = text.take_the_number_of(digits_of_a_field);
    if (!hour || *hour >= hours_of_a_day || !text.takes(':')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> minute = text.take_the_number_of(digits_of_a_field);
    if (!minute || *minute >= minutes_of_an_hour) [[unlikely]]
        return std::nullopt;
    return std::chrono::hours{*hour} + std::chrono::minutes{*minute};
}

inline std::optional<std::chrono::sys_days> take_the_date(characters_to_read &text) noexcept
{
    constexpr std::size_t digits_of_a_year = 4;
    constexpr std::size_t digits_of_a_field = 2;
    const std::optional<unsigned> year = text.take_the_number_of(digits_of_a_year);
    if (!year || !text.takes('-')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> month = text.take_the_number_of(digits_of_a_field);
    if (!month || !text.takes('-')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> day = text.take_the_number_of(digits_of_a_field);
    if (!day) [[unlikely]]
        return std::nullopt;
    const std::chrono::year_month_day date{std::chrono::year{static_cast<int>(*year)},
                                           std::chrono::month{*month}, std::chrono::day{*day}};
    if (!date.ok()) [[unlikely]]
        return std::nullopt;
    return std::chrono::sys_days{date};
}

inline std::optional<std::chrono::seconds> take_the_offset(characters_to_read &text) noexcept
{
    if (text.takes('Z') || text.takes('z'))
        return std::chrono::seconds{0};
    const bool is_west = text.takes('-');
    if (!is_west && !text.takes('+')) [[unlikely]]
        return std::nullopt;
    const std::optional<std::chrono::seconds> offset = take_the_time_of_day(text);
    return offset && is_west ? -*offset : offset;
}

constexpr bool is_the_start_of_a_month(std::chrono::sys_seconds instant) noexcept
{
    const auto day = std::chrono::floor<std::chrono::days>(instant);
    return day == instant && std::chrono::year_month_day{day}.day() == std::chrono::day{1};
}

inline std::optional<epoch_based_time> epoch_based_time_of(std::string_view date_time) noexcept
{
    constexpr std::size_t digits_of_a_second = 2;
    constexpr unsigned second_that_leaps = 60;
    characters_to_read text{date_time};
    const std::optional<std::chrono::sys_days> date = take_the_date(text);
    if (!date || !(text.takes('T') || text.takes('t'))) [[unlikely]]
        return std::nullopt;
    const std::optional<std::chrono::seconds> time = take_the_time_of_day(text);
    if (!time || !text.takes(':')) [[unlikely]]
        return std::nullopt;
    const std::optional<unsigned> second = text.take_the_number_of(digits_of_a_second);
    if (!second || *second > second_that_leaps) [[unlikely]]
        return std::nullopt;
    const bool has_a_fraction = text.takes('.');
    const std::string_view fraction = has_a_fraction ? text.take_while(is_a_decimal_digit) : "";
    if (has_a_fraction && fraction.empty()) [[unlikely]]
        return std::nullopt;
    const std::optional<std::chrono::seconds> offset = take_the_offset(text);
    if (!offset || !text.is_at_the_end()) [[unlikely]]
        return std::nullopt;
    const std::chrono::sys_seconds instant = *date + *time + std::chrono::seconds{*second} - *offset;
    if (*second == second_that_leaps && !is_the_start_of_a_month(instant)) [[unlikely]]
        return std::nullopt;
    return epoch_based_time{instant.time_since_epoch().count(), fraction};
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

struct ip_address {
    std::array<std::byte, bytes_of_an_ipv6_address> octets{};
    std::size_t size = 0;
    std::optional<std::uint8_t> length_of_the_prefix;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{octets}.first(size); }
};

inline bool takes_the_ipv4_address(characters_to_read &text, std::span<std::byte> octets) noexcept
{
    bool is_the_first = true;
    for (std::byte &octet : octets) {
        if (!is_the_first && !text.takes('.')) [[unlikely]]
            return false;
        is_the_first = false;
        const auto number = text.take_the_number_without_leading_zeros<std::uint8_t>();
        if (!number) [[unlikely]]
            return false;
        octet = std::byte{*number};
    }
    return true;
}

inline bool takes_the_ipv6_address(characters_to_read &text,
                                   std::span<std::byte, bytes_of_an_ipv6_address> octets) noexcept
{
    constexpr std::size_t greatest_count_of_digits = 4;
    const auto is_at_a_group = [&text] {
        return !text.is_at_the_end() && is_a_hexadecimal_digit(text.remaining().front());
    };
    std::span<std::byte> room = octets;
    std::optional<std::size_t> place_of_the_zeros;
    if (text.takes("::"))
        place_of_the_zeros = 0;
    while (is_at_a_group()) {
        characters_to_read behind_the_group = text;
        const std::string_view digits = behind_the_group.take_while(is_a_hexadecimal_digit);
        if (behind_the_group.is_at('.')) {
            if (room.size() < bytes_of_an_ipv4_address ||
                !takes_the_ipv4_address(text, room.first(bytes_of_an_ipv4_address))) [[unlikely]]
                return false;
            room = room.subspan(bytes_of_an_ipv4_address);
            break;
        }
        std::uint16_t group = 0;
        if (room.empty() || digits.size() > greatest_count_of_digits ||
            number_of_the_digits(digits, group, base_sixteen) != std::errc{}) [[unlikely]]
            return false;
        room.front() = static_cast<std::byte>(group >> bits_of_an_octet);
        room.subspan(1).front() = static_cast<std::byte>(group);
        room = room.subspan(sizeof group);
        text = behind_the_group;
        if (text.takes("::")) {
            if (place_of_the_zeros) [[unlikely]]
                return false;
            place_of_the_zeros = octets.size() - room.size();
        } else if (!text.takes(':')) {
            break;
        } else if (!is_at_a_group()) [[unlikely]] {
            return false;
        }
    }
    if (!place_of_the_zeros)
        return room.empty();
    const std::span<std::byte> behind = std::span<std::byte>{octets}.subspan(*place_of_the_zeros);
    std::ranges::rotate(behind, std::ranges::prev(behind.end(), std::ranges::ssize(room)));
    return !room.empty();
}

inline std::optional<ip_address> ip_address_of(std::string_view characters) noexcept
{
    characters_to_read text{characters};
    ip_address address;
    const bool is_ipv6 = characters.contains(':');
    address.size = is_ipv6 ? bytes_of_an_ipv6_address : bytes_of_an_ipv4_address;
    const bool is_an_address =
        is_ipv6 ? takes_the_ipv6_address(text, address.octets)
                : takes_the_ipv4_address(text, std::span{address.octets}.first(address.size));
    if (!is_an_address) [[unlikely]]
        return std::nullopt;
    if (text.takes('/')) {
        address.length_of_the_prefix = text.take_the_number_without_leading_zeros<std::uint8_t>();
        if (!address.length_of_the_prefix ||
            *address.length_of_the_prefix > address.size * bits_of_an_octet ||
            !every_bit_behind_the_prefix_is_zero(address.used(), *address.length_of_the_prefix)) [[unlikely]]
            return std::nullopt;
    }
    if (!text.is_at_the_end()) [[unlikely]]
        return std::nullopt;
    return address;
}

enum class container_of_the_text : std::uint8_t {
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

struct open_container_of_the_text {
    container_of_the_text kind;
    std::string_view text_at_its_start;
    std::size_t place_in_the_message;
    std::uint64_t count_of_items;
};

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

class reader_of_the_notation
{
  public:
    reader_of_the_notation(std::vector<std::byte> &destination, std::string_view notation,
                           separator_of_the_items before) noexcept
        : message{destination}, text{notation}, whole_text{notation}, before_the_next{before},
          size_behind_the_whole_items{destination.size()}
    {
    }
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

    bool reads_the_sequence()
    {
        if (!takes_what_separates_two_items()) [[unlikely]]
            return false;
        while (!text.is_at_the_end() || count_of_open_containers != 0) {
            const std::size_t count_before = count_of_open_containers;
            if (!takes_a_scalar_or_opens_a_container()) [[unlikely]]
                return false;
            if (count_of_open_containers != count_before) {
                if (!takes_the_blank_space()) [[unlikely]]
                    return false;
                if (innermost().kind == container_of_the_text::tag || !is_at_the_end_of_the_innermost())
                    continue;
                if (!closes_the_innermost()) [[unlikely]]
                    return false;
            }
            for (bool is_before_an_item = false; !is_before_an_item;) {
                if (count_of_open_containers == 0) {
                    before_the_next = separator_of_the_items::is_missing;
                    if (is_behind_a_closing_bracket() || is_at_a_separator())
                        size_behind_the_whole_items = message.size();
                    if (!takes_what_separates_two_items()) [[unlikely]]
                        return false;
                    size_behind_the_whole_items = message.size();
                    break;
                }
                ++innermost().count_of_items;
                if (!takes_what_stands_behind_an_item(is_before_an_item)) [[unlikely]]
                    return false;
            }
        }
        return true;
    }

  private:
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
        text = characters_to_read{place};
        return fails_with(code);
    }
    bool takes_the_blank_space() noexcept { return text.takes_the_blank_space(blank_of_the_notation); }

    open_container_of_the_text &innermost() noexcept
    {
        return std::span{containers}.first(count_of_open_containers).back();
    }
    bool is_at_the_end_of_the_innermost() noexcept
    {
        return text.remaining().starts_with(token_that_closes(innermost().kind));
    }

    void append(std::string_view characters)
    {
        message.append_range(std::as_bytes(std::span<const char>{characters}));
    }
    void append(const shortest_head &head) { message.append_range(head.used()); }
    std::size_t reserve_the_initial_byte()
    {
        const std::size_t place = message.size();
        message.push_back(std::byte{});
        return place;
    }
    std::span<std::byte> content_behind(std::size_t place) noexcept
    {
        return std::span{message}.subspan(place).subspan(rfc8949::size_of_initial_byte);
    }
    void put_the_head_at(std::size_t place, major_type major, std::uint64_t argument)
    {
        const shortest_head head = head_in_shortest_form(major, argument);
        std::span{message}.subspan(place).front() = head.used().front();
        const auto behind_the_initial_byte =
            std::ranges::next(message.begin(), static_cast<std::ptrdiff_t>(place + 1));
        message.insert_range(behind_the_initial_byte, head.used().subspan(rfc8949::size_of_initial_byte));
    }
    void put_the_head_of_the_string_at(std::size_t place, major_type major)
    {
        put_the_head_at(place, major, content_behind(place).size());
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
        if (count_of_open_containers == containers.size()) [[unlikely]]
            return fails_with(errc::nested_too_deep);
        if (!text.takes(token)) [[unlikely]]
            return false;
        const std::size_t place =
            kind == container_of_the_text::tag ? message.size() : reserve_the_initial_byte();
        ++count_of_open_containers;
        innermost() = {kind, text_at_its_start, place, 0};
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
        switch (container.kind) {
        case container_of_the_text::array:
            put_the_head_at(container.place_in_the_message, major_type::array, container.count_of_items);
            return true;
        case container_of_the_text::map:
            put_the_head_at(container.place_in_the_message, major_type::map, container.count_of_items / 2);
            return true;
        case container_of_the_text::tag:
            return true;
        case container_of_the_text::sequence:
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
        const bool is_a_text =
            !content_behind(container.place_in_the_message).empty() &&
            major_type_of_the_first_item_behind(container.place_in_the_message) == major_type::text_string;
        const bool joins_strings =
            container.kind == container_of_the_text::b1 || container.kind == container_of_the_text::t1;
        if (!(joins_strings || container.count_of_items == 1) ||
            !the_strings_are_joined_behind(container.place_in_the_message)) [[unlikely]]
            return fails_at(container.text_at_its_start, errc::not_valid_edn);
        return applies_the_prefix(container.kind, is_a_text, container.place_in_the_message,
                                  container.text_at_its_start) &&
               takes_an_encoding_indicator();
    }

    major_type major_type_of_the_first_item_behind(std::size_t place) noexcept
    {
        head found{};
        std::ignore = read_head(start_at(std::span<const std::byte>{content_behind(place)}), found);
        return found.major;
    }

    bool the_strings_are_joined_behind(std::size_t place)
    {
        const std::span<std::byte> items = content_behind(place);
        std::span<std::byte> items_left = items;
        std::span<std::byte> room = items;
        while (!items_left.empty()) {
            head found{};
            const cursor<std::byte> behind_the_head =
                read_head(start_at(std::span<const std::byte>{items_left}), found);
            if (found.major != major_type::byte_string && found.major != major_type::text_string) [[unlikely]]
                return false;
            const auto size = saturating_cast<std::size_t>(found.argument);
            const std::span<std::byte> content_and_rest = items_left.last(behind_the_head.remaining());
            std::ranges::copy(content_and_rest.first(size), room.begin());
            room = room.subspan(size);
            items_left = content_and_rest.subspan(size);
        }
        message.resize(message.size() - room.size());
        return true;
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
            std::span{message}.subspan(place).front() =
                static_cast<std::byte>(initial_byte_of(major_type::simple_or_float, information));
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
        shortest_head number = head_of_the_integer(time->seconds);
        if (!time->digits_of_the_fraction.empty()) {
            double with_the_fraction = 0;
            if (number_of_the_digits(decimal_number_of(*time), with_the_fraction) != std::errc{}) [[unlikely]]
                return fails_at(text_at_its_start, errc::result_out_of_range);
            number = float_in_shortest_form(std::bit_cast<std::uint64_t>(with_the_fraction));
        }
        message.resize(place);
        if (has_a_tag)
            append(head_in_shortest_form(major_type::tag, tag_of_an_epoch_based_time));
        append(number);
        return true;
    }

    static shortest_head head_of_the_integer(std::int64_t number) noexcept
    {
        return number < 0
                   ? head_in_shortest_form(major_type::negative_integer,
                                           static_cast<std::uint64_t>(-1 - number))
                   : head_in_shortest_form(major_type::unsigned_integer, static_cast<std::uint64_t>(number));
    }

    bool the_ip_address_becomes_bytes_at(std::size_t place, bool has_a_tag,
                                         std::string_view text_at_its_start)
    {
        const std::optional<ip_address> address = ip_address_of(content_as_characters_behind(place));
        if (!address) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        std::span<const std::byte> octets = address->used();
        message.resize(place);
        if (has_a_tag)
            append(head_in_shortest_form(
                major_type::tag, octets.size() == bytes_of_an_ipv4_address ? tag_of_ipv4 : tag_of_ipv6));
        if (address->length_of_the_prefix) {
            constexpr std::uint64_t length_and_octets = 2;
            append(head_in_shortest_form(major_type::array, length_and_octets));
            append(head_in_shortest_form(major_type::unsigned_integer, *address->length_of_the_prefix));
            const auto zeros_at_the_end =
                octets | std::views::reverse |
                std::views::take_while([](std::byte b) { return b == std::byte{}; });
            octets = octets.first(octets.size() -
                                  static_cast<std::size_t>(std::ranges::distance(zeros_at_the_end)));
        }
        append(head_in_shortest_form(major_type::byte_string, octets.size()));
        message.append_range(octets);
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
        characters_to_read digits{content_as_characters_behind(place)};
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
        message.resize(message.size() - room.size());
        return true;
    }

    bool the_digits_of_base_64_become_bytes_behind(std::size_t place)
    {
        characters_to_read digits{content_as_characters_behind(place)};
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
        message.resize(message.size() - room.size());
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

    bool appends_the_simple_value(std::uint64_t number)
    {
        append(head_in_shortest_form(major_type::simple_or_float, number));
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
        append(head_in_shortest_form(major_type::tag, number));
        return opens("(", container_of_the_text::tag, text_at_its_start);
    }

    bool appends_the_floating_point_number(double number)
    {
        append(float_in_shortest_form(std::bit_cast<std::uint64_t>(number)));
        return takes_an_encoding_indicator();
    }

    bool appends_the_integer(std::string_view digits, bool is_negative, int base,
                             std::string_view text_at_its_start)
    {
        std::uint64_t magnitude = 0;
        if (number_of_the_digits(digits, magnitude, base) == std::errc{}) [[likely]] {
            const bool is_below_zero = is_negative && magnitude != 0;
            append(head_in_shortest_form(is_below_zero ? major_type::negative_integer
                                                       : major_type::unsigned_integer,
                                         is_below_zero ? magnitude - 1 : magnitude));
            return true;
        }
        return the_integer_above_64_bits_is_appended(digits, is_negative, base) ||
               fails_at(text_at_its_start, errc::result_out_of_range);
    }

#if defined(WITH_GMP)
    bool the_integer_above_64_bits_is_appended(std::string_view digits, bool is_negative, int base)
    {
        mpz_class number;
        if (number.set_str(std::string{digits}, base) != 0) [[unlikely]]
            return false;
        if (is_negative)
            mpz_neg(number.get_mpz_t(), number.get_mpz_t());
        growing_sink<std::byte, std::allocator<std::byte>> sink{message};
        detail::append(sink, number);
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
        growing_sink<std::byte, std::allocator<std::byte>> sink{message};
        append_the_number_and_its_sign(sink, is_negative ? magnitude - 1 : magnitude, is_negative);
        return true;
    }
#else
    bool the_integer_above_64_bits_is_appended(std::string_view, bool, int) noexcept { return false; }
#endif

    bool takes_a_quoted_string()
    {
        const char quote = text.take(1).front();
        for (;;) {
            append(text.take_while([quote](char c) {
                return c != quote && c != '\\' && is_ascii(c) && (!is_a_control_character(c) || c == '\n');
            }));
            if (text.takes(quote))
                return true;
            if (text.takes('\r'))
                continue;
            if (text.is_at('\\')) {
                if (!takes_an_escape(quote)) [[unlikely]]
                    return false;
                continue;
            }
            if (text.is_at_the_end() || is_ascii(text.remaining().front())) [[unlikely]]
                return false;
            const std::string_view character = text.take_the_character_of_several_octets();
            if (character.empty()) [[unlikely]]
                return false;
            append(character);
        }
    }

    bool takes_an_escape(char quote)
    {
        const std::string_view text_at_its_start = text.remaining();
        text.take(1);
        if (text.is_at_the_end()) [[unlikely]]
            return false;
        const char escaped = text.take(1).front();
        switch (escaped) {
        case 'b':
            append("\b");
            return true;
        case 'f':
            append("\f");
            return true;
        case 'n':
            append("\n");
            return true;
        case 'r':
            append("\r");
            return true;
        case 't':
            append("\t");
            return true;
        case '\\':
            append("\\");
            return true;
        case '"':
        case '\'':
            if (escaped != quote) [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            message.push_back(static_cast<std::byte>(escaped));
            return true;
        case '/':
            if (quote != '"') [[unlikely]]
                return fails_at(text_at_its_start, errc::not_valid_edn);
            append("/");
            return true;
        case 'u':
            break;
        default:
            return fails_at(text_at_its_start, errc::not_valid_edn);
        }
        const std::optional<char32_t> character = take_the_character_of_its_number();
        if (!character && text.is_at_the_end()) [[unlikely]]
            return false;
        const bool is_refused = !character || !is_a_unicode_scalar_value(*character) ||
                                (quote == '\'' && *character >= first_printable_character &&
                                 *character <= last_printable_character);
        if (is_refused) [[unlikely]]
            return fails_at(text_at_its_start, errc::not_valid_edn);
        message.append_range(octets_of(*character).used());
        return true;
    }

    std::optional<char32_t> take_the_character_of_its_number() noexcept
    {
        if (text.takes('{')) {
            const std::string_view digits = text.take_while(is_a_hexadecimal_digit);
            const std::optional<char32_t> number = character_of_the_digits(digits);
            return text.takes('}') ? number : std::nullopt;
        }
        const std::optional<char32_t> first = take_four_digits();
        if (!first || *first < rfc3629::first_surrogate || *first >= first_low_surrogate)
            return first;
        if (!text.takes("\\u")) [[unlikely]]
            return std::nullopt;
        const std::optional<char32_t> second = take_four_digits();
        if (!second || *second < first_low_surrogate || *second > rfc3629::last_surrogate) [[unlikely]]
            return std::nullopt;
        return first_character_of_two_surrogates +
               ((*first - rfc3629::first_surrogate) << bits_of_a_low_surrogate) +
               (*second - first_low_surrogate);
    }

    std::optional<char32_t> take_four_digits() noexcept
    {
        std::size_t count = 0;
        return character_of_the_digits(text.take_while([&count](char c) {
            return is_a_hexadecimal_digit(c) && count++ < digits_of_an_escape;
        }),
                                       digits_of_an_escape);
    }

    static std::optional<char32_t> character_of_the_digits(std::string_view digits,
                                                           std::size_t least_count = 1) noexcept
    {
        std::uint32_t number = 0;
        if (digits.size() < least_count || number_of_the_digits(digits, number, base_sixteen) != std::errc{})
            [[unlikely]]
            return std::nullopt;
        return char32_t{number};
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
        const std::span<std::byte> written = std::span{message}.subspan(place);
        if (written.empty())
            return;
        const bool starts_with_a_newline = to_uint8(written.front()) == '\n';
        const bool stands_between_spaces =
            written.size() > 1 && to_uint8(written.front()) == ' ' && to_uint8(written.back()) == ' ';
        if (stands_between_spaces)
            message.pop_back();
        if (starts_with_a_newline || stands_between_spaces)
            message.erase(std::ranges::next(message.begin(), static_cast<std::ptrdiff_t>(place)));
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

    std::vector<std::byte> &message;
    characters_to_read text;
    std::string_view whole_text;
    separator_of_the_items before_the_next;
    std::size_t size_behind_the_whole_items;
    errc reason{};
    std::size_t count_of_open_containers = 0;
    std::array<open_container_of_the_text, greatest_count_of_open_containers> containers{};
};

decode_result append_the_items_of_the_text(std::vector<std::byte> &message, std::string_view text)
{
    if (the_two_overlap(text, view_as<char>(std::span<const std::byte>{message}))) [[unlikely]]
        throw_invalid_argument("cbor: parse_edn does not read a text that stands in its own message");
    size_that_comes_back_after_a_throw<std::vector<std::byte>> guard{message};
    reader_of_the_notation reader{message, text, separator_of_the_items::is_complete};
    if (!reader.reads_the_sequence()) [[unlikely]]
        return {reader.offset(), reader.error()};
    guard.is_kept = true;
    return {text.size(), errc{}};
}

end_of_the_items append_the_items_up_to_a_fault(std::vector<std::byte> &message, std::string_view text,
                                                separator_of_the_items before)
{
    size_that_comes_back_after_a_throw<std::vector<std::byte>> guard{message};
    reader_of_the_notation reader{message, text, before};
    const errc error = reader.reads_the_sequence() ? errc{} : reader.error();
    guard.size = reader.size_of_the_message_behind_the_whole_items();
    return {{reader.offset(), error}, reader.separator_before_the_next()};
}

} // namespace detail::edn

} // namespace cbor
