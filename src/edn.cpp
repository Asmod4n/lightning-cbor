// The text of cbor::diagnose. A floating-point number has an exponent where Number::toString of ECMA-262
// gives it one. https://tc39.es/ecma262/#sec-numeric-types-number-tostring
#include "edn_common.hpp"
#include "edn_time.hpp"

#include <cbor/detail/find_the_error.hpp>
#include <cbor/detail/sink.hpp>
#include <cbor/detail/skip.hpp>
#include <cbor/detail/time_tags.hpp>
#include <cbor/edn.hpp>
#include <cbor/ip.hpp>
#if defined(WITH_GMP)
#include <cbor/gmp.hpp>
#endif

#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <memory>
#include <optional>

namespace cbor
{

namespace detail::edn
{

inline constexpr std::size_t greatest_count_of_characters_of_a_number = 32;
inline constexpr std::uint64_t items_of_a_pair = 2;
inline constexpr std::string_view hexadecimal_digits = "0123456789abcdef";
inline constexpr unsigned bits_of_a_hexadecimal_digit = 4;
inline constexpr std::uint8_t mask_of_a_hexadecimal_digit = 0xf;
inline constexpr std::uint8_t first_character_that_is_no_control_character = 0x20;
inline constexpr std::uint8_t delete_character = 0x7f;
inline constexpr double least_number_with_no_exponent = 1e-6;
inline constexpr double least_large_number_with_an_exponent = 1e21;

inline constexpr std::uint64_t tag_of_a_period = 1003;
inline constexpr std::uint64_t no_tag = std::numeric_limits<std::uint64_t>::max();

struct open_container {
    major_type major;
    std::uint64_t items_of_the_whole;
    std::uint64_t items_left;
    std::uint64_t tag_that_gives_the_meaning = no_tag;
    bool is_in_utc = false;
    bool is_behind_the_key_of_the_base_time = false;

    constexpr bool has_the_meaning_of(std::uint64_t tag) const noexcept
    {
        return tag_that_gives_the_meaning == tag;
    }
    constexpr std::uint64_t count_of_items_up_to_this() const noexcept
    {
        return items_of_the_whole - items_left;
    }
    constexpr bool is_at_a_key() const noexcept { return items_left % items_of_a_pair != 0; }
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
    static_assert(hexadecimal_digits.size() == std::size_t{1} << bits_of_a_hexadecimal_digit);
    static_assert(hexadecimal_digits.size() == std::size_t{mask_of_a_hexadecimal_digit} + 1);
    static_assert(std::numeric_limits<std::uint8_t>::digits == 2 * bits_of_a_hexadecimal_digit);
    const std::span<const char> digits{hexadecimal_digits};
    text.push_back(digits.subspan(unsigned{octet} >> bits_of_a_hexadecimal_digit).front());
    text.push_back(digits.subspan(unsigned{octet} & mask_of_a_hexadecimal_digit).front());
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

constexpr bool stands_for_itself_in_a_string(std::uint8_t octet, char quote) noexcept
{
    return octet >= first_character_that_is_no_control_character && octet < rfc3629::tail_octet &&
           octet != to_uint8(quote) && octet != '\\';
}

constexpr void append_the_escape_of(std::string &text, std::uint8_t octet)
{
    text.push_back('\\');
    switch (octet) {
    case '"':
        text.push_back('"');
        return;
    case '\'':
        text.push_back('\'');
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
constexpr bool the_utf8_is_appended_as_a_string(std::string &text, std::span<const B> content, char quote)
{
    text.push_back(quote);
    while (!content.empty()) {
        const auto first_other = std::ranges::find_if_not(
            content, [quote](B octet) { return stands_for_itself_in_a_string(to_uint8(octet), quote); });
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
    text.push_back(quote);
    return true;
}

constexpr bool is_a_control_character_with_no_place_in_prose(std::uint8_t octet) noexcept
{
    return (octet < first_character_that_is_no_control_character && octet != '\t' && octet != '\n' &&
            octet != '\r') ||
           octet == delete_character;
}

template <byte B> constexpr void append_the_byte_string(std::string &text, std::span<const B> content)
{
    const std::size_t size_before = text.size();
    const bool holds_a_control_character = std::ranges::any_of(
        content, [](B octet) { return is_a_control_character_with_no_place_in_prose(to_uint8(octet)); });
    if (!holds_a_control_character && the_utf8_is_appended_as_a_string(text, content, '\''))
        return;
    text.resize(size_before);
    append_the_prefixed_literal(text, "h", content);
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

struct seconds_and_digits_of_the_fraction {
    std::int64_t seconds;
    std::string digits;
};

inline std::optional<seconds_and_digits_of_the_fraction> time_of_the_integer(const head &found)
{
    constexpr auto greatest = static_cast<std::uint64_t>(last_second_of_the_year_9999);
    constexpr auto greatest_of_a_negative = static_cast<std::uint64_t>(-1 - first_second_of_the_year_0000);
    if (found.major == major_type::unsigned_integer && found.argument <= greatest)
        return seconds_and_digits_of_the_fraction{static_cast<std::int64_t>(found.argument), {}};
    if (found.major == major_type::negative_integer && found.argument <= greatest_of_a_negative)
        return seconds_and_digits_of_the_fraction{-1 - static_cast<std::int64_t>(found.argument), {}};
    return std::nullopt;
}

inline std::optional<seconds_and_digits_of_the_fraction> time_of_the_floating_point_number(double number)
{
    const double seconds = std::floor(number);
    const bool is_a_time =
        seconds >= static_cast<double>(first_second_of_the_year_0000) &&
        seconds <= static_cast<double>(last_second_of_the_year_9999) &&
        (std::abs(number) >= least_number_with_no_exponent || (number == 0 && !std::signbit(number)));
    if (!is_a_time)
        return std::nullopt;
    std::string decimal;
    append_the_finite_number(decimal, number);
    std::string digits = decimal.substr(decimal.find('.') + 1);
    return seconds_and_digits_of_the_fraction{
        static_cast<std::int64_t>(seconds), number < 0 ? one_minus_the_fraction(std::move(digits)) : digits};
}

inline bool the_date_time_is_appended(std::string &text, std::string_view prefix, const head &found)
{
    const std::optional<seconds_and_digits_of_the_fraction> time =
        is_a_floating_point_number(found)
            ? time_of_the_floating_point_number(std::bit_cast<double>(bits_of_double_precision(found)))
            : time_of_the_integer(found);
    if (!time)
        return false;
    std::format_to(std::back_inserter(text), "{}'{:%FT%T}{}{}Z'", prefix,
                   std::chrono::sys_seconds{std::chrono::seconds{time->seconds}},
                   time->digits.empty() ? "" : ".", time->digits);
    return true;
}

template <byte B>
constexpr bool the_time_is_in_utc(cursor<B> at, std::uint64_t pairs, std::span<const B> encoded)
{
    constexpr std::uint64_t critical_key_of_the_timescale = 13;
    constexpr std::uint64_t argument_of_the_key_minus_1 = 0;
    constexpr std::uint64_t argument_of_the_key_minus_13 = 12;
    report_of_the_error report;
    for (std::uint64_t pair = 0; pair < pairs; ++pair) {
        head key{};
        std::ignore = read_head(at, key);
        at = skip_data_items(std::move(at), 1, encoded, report);
        if (!at) [[unlikely]]
            return false;
        const bool is_the_timescale =
            (key.major == major_type::unsigned_integer && key.argument == critical_key_of_the_timescale) ||
            (key.major == major_type::negative_integer &&
             (key.argument == argument_of_the_key_minus_1 || key.argument == argument_of_the_key_minus_13));
        head value{};
        std::ignore = read_head(at, value);
        if (is_the_timescale && (value.major != major_type::unsigned_integer || value.argument != 0))
            return false;
        at = skip_data_items(std::move(at), 1, encoded, report);
        if (!at) [[unlikely]]
            return false;
    }
    return true;
}

inline void append_the_ipv4_address(std::string &text, std::span<const std::byte> octets)
{
    std::string_view separator;
    for (const std::byte octet : octets) {
        text.append(separator);
        append_the_characters_of(text, std::to_integer<unsigned>(octet));
        separator = ".";
    }
}

inline void append_the_ipv6_address(std::string &text,
                                    std::span<const std::byte, bytes_of_an_ipv6_address> octets)
{
    constexpr int base_sixteen = 16;
    constexpr std::size_t count_of_groups = bytes_of_an_ipv6_address / sizeof(std::uint16_t);
    constexpr std::array prefix_of_a_mapped_ipv4_address{
        std::byte{}, std::byte{}, std::byte{}, std::byte{}, std::byte{},     std::byte{},
        std::byte{}, std::byte{}, std::byte{}, std::byte{}, std::byte{0xff}, std::byte{0xff}};
    if (std::ranges::equal(octets.first<prefix_of_a_mapped_ipv4_address.size()>(),
                           prefix_of_a_mapped_ipv4_address)) {
        text.append("::ffff:");
        append_the_ipv4_address(text, octets.last<bytes_of_an_ipv4_address>());
        return;
    }
    std::array<std::uint16_t, count_of_groups> groups{};
    for (auto &&[group, pair] : std::views::zip(groups, chunk<sizeof(std::uint16_t)>(octets)))
        group = static_cast<std::uint16_t>((unsigned{to_uint8(pair.front())} << bits_of_an_octet) |
                                           to_uint8(pair.back()));
    std::size_t place_of_the_zeros = count_of_groups;
    std::size_t count_of_zeros = 1;
    for (std::size_t place = 0; place < count_of_groups; ++place) {
        const auto from_here = std::span{groups}.subspan(place);
        const auto zeros = static_cast<std::size_t>(std::ranges::distance(
            from_here | std::views::take_while([](std::uint16_t group) { return group == 0; })));
        if (zeros > count_of_zeros) {
            place_of_the_zeros = place;
            count_of_zeros = zeros;
        }
    }
    const auto append_the_groups = [&text](std::span<const std::uint16_t> some_groups) {
        std::string_view separator;
        for (const std::uint16_t group : some_groups) {
            text.append(separator);
            append_the_characters_of(text, group, base_sixteen);
            separator = ":";
        }
    };
    append_the_groups(std::span{groups}.first(place_of_the_zeros));
    if (place_of_the_zeros == count_of_groups)
        return;
    text.append("::");
    append_the_groups(std::span{groups}.subspan(place_of_the_zeros + count_of_zeros));
}

inline void append_the_ip_address(std::string &text, std::string_view prefix,
                                  std::span<const std::byte> octets,
                                  std::optional<std::uint64_t> length_of_the_prefix)
{
    text.append(prefix);
    text.push_back('\'');
    if (octets.size() == bytes_of_an_ipv4_address)
        append_the_ipv4_address(text, octets);
    else
        append_the_ipv6_address(text, octets.first<bytes_of_an_ipv6_address>());
    if (length_of_the_prefix) {
        text.push_back('/');
        append_the_characters_of(text, *length_of_the_prefix);
    }
    text.push_back('\'');
}

constexpr std::size_t size_of_the_address_of(std::uint64_t tag) noexcept
{
    return tag == tag_of_ipv4 ? bytes_of_an_ipv4_address : tag == tag_of_ipv6 ? bytes_of_an_ipv6_address : 0;
}

template <byte B>
cursor<B> append_the_ip_address_behind_the_tag(std::string &text, cursor<B> behind_the_tag,
                                               std::size_t size_of_the_address)
{
    constexpr std::uint64_t length_and_octets = 2;
    std::optional<std::uint64_t> length_of_the_prefix;
    head found{};
    cursor<B> at = read_head(std::move(behind_the_tag), found);
    if (at && found.major == major_type::array && found.argument == length_and_octets) {
        head length{};
        at = read_head(std::move(at), length);
        if (!at || length.major != major_type::unsigned_integer ||
            length.argument > size_of_the_address * bits_of_an_octet)
            return {};
        length_of_the_prefix = length.argument;
        at = read_head(std::move(at), found);
    }
    if (!at || found.major != major_type::byte_string || found.argument > size_of_the_address)
        return {};
    const front_and_rest<B> parts = split_at(std::move(at), found.argument);
    if (!parts.rest())
        return {};
    const std::span<const std::byte> content = view_as<std::byte>(parts.front());
    const bool is_valid = length_of_the_prefix
                              ? every_bit_behind_the_prefix_is_zero(content, *length_of_the_prefix) &&
                                    (content.empty() || content.back() != std::byte{})
                              : content.size() == size_of_the_address;
    if (!is_valid)
        return {};
    std::array<std::byte, bytes_of_an_ipv6_address> octets{};
    std::ranges::copy(content, octets.begin());
    append_the_ip_address(text, "IP", std::span{octets}.first(size_of_the_address), length_of_the_prefix);
    return parts.rest();
}

constexpr std::uint64_t tag_that_gives_the_meaning_of(const head &found,
                                                      std::span<const open_container> around) noexcept
{
    constexpr std::uint64_t count_of_the_times_of_a_period = 2;
    if (found.major == major_type::tag)
        return found.argument;
    if (around.empty())
        return no_tag;
    const open_container &parent = around.back();
    if (parent.major == major_type::tag)
        return parent.tag_that_gives_the_meaning;
    const bool is_a_time_of_a_period = found.major == major_type::map && parent.major == major_type::array &&
                                       parent.has_the_meaning_of(tag_of_a_period) &&
                                       parent.count_of_items_up_to_this() <= count_of_the_times_of_a_period;
    return is_a_time_of_a_period ? tag_of_an_extended_time : no_tag;
}

template <byte B>
constexpr open_container container_of(const head &found, std::span<const open_container> around,
                                      const cursor<B> &behind_the_head, std::span<const B> encoded)
{
    const std::uint64_t items = found.major == major_type::tag ? 1
                                : found.major == major_type::map
                                    ? saturating_mul(found.argument, items_of_a_pair)
                                    : found.argument;
    open_container opened{found.major, items, items, tag_that_gives_the_meaning_of(found, around)};
    opened.is_in_utc = found.major == major_type::map && opened.has_the_meaning_of(tag_of_an_extended_time) &&
                       the_time_is_in_utc(behind_the_head, found.argument, encoded);
    return opened;
}

template <byte B>
void append_the_byte_string_in(std::string &text, std::span<const open_container> around,
                               std::span<const B> content)
{
    if (around.empty()) {
        append_the_byte_string(text, content);
        return;
    }
    const open_container &parent = around.back();
    const std::size_t size_of_the_address =
        parent.major == major_type::array ? size_of_the_address_of(parent.tag_that_gives_the_meaning) : 0;
    if (size_of_the_address != 0 && content.size() == size_of_the_address &&
        parent.count_of_items_up_to_this() == 1)
        append_the_ip_address(text, "ip", view_as<std::byte>(content), std::nullopt);
    else if (size_of_the_address != 0 || parent.major == major_type::tag)
        append_the_prefixed_literal(text, "h", content);
    else
        append_the_byte_string(text, content);
}

inline bool the_base_time_is_appended(std::string &text, std::span<open_container> around, const head &found)
{
    constexpr std::uint64_t key_of_the_base_time = 1;
    if (around.empty() || !around.back().is_in_utc)
        return false;
    open_container &parent = around.back();
    if (parent.is_at_a_key()) {
        parent.is_behind_the_key_of_the_base_time =
            found.major == major_type::unsigned_integer && found.argument == key_of_the_base_time;
        return false;
    }
    return parent.is_behind_the_key_of_the_base_time && the_date_time_is_appended(text, "dt", found);
}

template <byte B>
cursor<B> append_the_tagged_item_as_one_literal(std::string &text, const head &tag, const cursor<B> &at)
{
    if (is_the_tag_of_a_bignum(tag)) {
        std::span<const B> content;
        cursor<B> behind_the_bignum = read_the_bignum_behind_the_tag(at, content);
        const bool is_appended =
            behind_the_bignum &&
            the_bignum_is_appended_in_decimal(text, content, tag.argument == tag_of_a_negative_bignum);
        return is_appended ? behind_the_bignum : cursor<B>{};
    }
    if (tag.argument == tag_of_an_epoch_based_time) {
        head number{};
        cursor<B> behind_the_number = read_head(at, number);
        return behind_the_number && the_date_time_is_appended(text, "DT", number) ? behind_the_number
                                                                                  : cursor<B>{};
    }
    const std::size_t size_of_the_address = size_of_the_address_of(tag.argument);
    return size_of_the_address != 0 ? append_the_ip_address_behind_the_tag(text, at, size_of_the_address)
                                    : cursor<B>{};
}

template <byte B>
cursor<B> append_the_data_item(std::string &text, cursor<B> at, std::span<const B> encoded,
                               report_of_the_error &report)
{
    std::array<open_container, greatest_count_of_open_containers> containers{};
    std::size_t count_of_open_containers = 0;
    for (;;) {
        const std::size_t place_of_the_head = place_in(encoded, at);
        head found{};
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
        const std::span<open_container> around = std::span{containers}.first(count_of_open_containers);
        const bool is_a_base_time = the_base_time_is_appended(text, around, found);
        switch (found.major) {
        case major_type::unsigned_integer:
            if (!is_a_base_time)
                append_the_characters_of(text, found.argument);
            break;
        case major_type::negative_integer:
            if (!is_a_base_time)
                append_the_negative_integer(text, found.argument);
            break;
        case major_type::byte_string:
        case major_type::text_string: {
            front_and_rest<B> content =
                split_at_or_report_the_end(std::move(at), found.argument, encoded, report);
            if (!content.rest()) [[unlikely]]
                return {};
            if (found.major == major_type::byte_string) {
                append_the_byte_string_in(text, around, content.front());
            } else if (!the_utf8_is_appended_as_a_string(text, content.front(), '"')) [[unlikely]] {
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
            if (!is_a_base_time)
                append_the_simple_value_or_the_float(text, found);
            break;
        case major_type::tag:
            if (cursor<B> behind_the_literal = append_the_tagged_item_as_one_literal(text, found, at)) {
                at = std::move(behind_the_literal);
                break;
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
            std::span{containers}.first(count_of_open_containers).back() =
                container_of(found, std::span<const open_container>{around}, at, encoded);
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
        if (count_of_open_containers == 0)
            return at;
    }
}

decode_result append_the_first_data_item(std::string &text, std::span<const std::byte> encoded)
{
    if (the_two_overlap(view_as<char>(encoded), text)) [[unlikely]]
        throw_invalid_argument("cbor: diagnose does not read bytes that stand in its own text");
    size_that_comes_back_after_a_throw<std::string> guard{text};
    report_of_the_error report;
    const auto end = append_the_data_item(text, start_at(encoded), encoded, report);
    if (!end) [[unlikely]]
        return report.found;
    guard.is_kept = true;
    return {encoded.size() - end.remaining(), errc{}};
}

} // namespace detail::edn

} // namespace cbor
