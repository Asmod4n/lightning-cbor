// The addresses and the networks of IPv4 and IPv6 as data items and as text (RFC 9164; RFC 5952; RFC 4632,
// section 3.1). https://www.rfc-editor.org/rfc/rfc9164
#ifndef CBOR_IP_HPP
#define CBOR_IP_HPP

#include "detail/bytes.hpp"
#include "detail/characters_to_read.hpp"
#include "detail/checks.hpp"
#include "detail/concepts.hpp"
#include "detail/head_write.hpp"
#include "detail/skip.hpp"
#include "error.hpp"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>

namespace cbor
{
namespace detail
{

inline constexpr std::uint64_t tag_of_ipv4 = 52;
inline constexpr std::uint64_t tag_of_ipv6 = 54;
inline constexpr std::size_t bytes_of_an_ipv4_address = 4;
inline constexpr std::size_t bytes_of_an_ipv6_address = 16;
inline constexpr std::size_t bits_of_an_octet = std::numeric_limits<std::uint8_t>::digits;
inline constexpr std::uint64_t items_of_a_prefix = 2;

inline constexpr const char *prefix_is_no_network =
    "cbor: the prefix of a cbor::ip_network is longer than the address, or the address has a bit behind it";

constexpr std::byte bits_behind_the_prefix(std::size_t length_of_the_prefix) noexcept
{
    return std::byte{std::numeric_limits<std::uint8_t>::max()} >>
           std::min(length_of_the_prefix, bits_of_an_octet);
}

constexpr bool every_bit_behind_the_prefix_is_zero(std::span<const std::byte> address,
                                                   std::size_t length_of_the_prefix) noexcept
{
    std::size_t bits_left = length_of_the_prefix;
    return std::ranges::all_of(address, [&bits_left](std::byte octet) {
        const std::byte behind_the_prefix = bits_behind_the_prefix(bits_left);
        bits_left -= std::min(bits_left, bits_of_an_octet);
        return (octet & behind_the_prefix) == std::byte{};
    });
}

} // namespace detail

/// An address of IPv4 or of IPv6. It is `0.0.0.0` until something sets it. In a message it is a byte string
/// of 4 bytes behind tag 52, or of 16 bytes behind tag 54 (RFC 9164, section 3.1.1). Each address of IPv4 is
/// less than each address of IPv6, and in one of the two the octets give the order. `cbor::schema` does not
/// take it.
class ip_address
{
  public:
    constexpr ip_address() noexcept = default;
    constexpr explicit ip_address(
        const std::array<std::byte, detail::bytes_of_an_ipv4_address> &octets) noexcept
    {
        std::ranges::copy(octets, held.begin());
    }
    constexpr explicit ip_address(
        const std::array<std::byte, detail::bytes_of_an_ipv6_address> &octets) noexcept
        : holds_ipv6{true}, held{octets}
    {
    }
    constexpr bool is_v4() const noexcept { return !holds_ipv6; }
    constexpr bool is_v6() const noexcept { return holds_ipv6; }
    /// The 4 or 16 bytes of the address in network byte order. The span is valid as long as the address
    /// lives.
    constexpr std::span<const std::byte> octets() const & noexcept CBOR_LIFETIMEBOUND
    {
        return std::span{held}.first(holds_ipv6 ? detail::bytes_of_an_ipv6_address
                                                : detail::bytes_of_an_ipv4_address);
    }
    void octets() const && = delete;
    constexpr auto operator<=>(const ip_address &) const noexcept = default;

  private:
    bool holds_ipv6 = false;
    std::array<std::byte, detail::bytes_of_an_ipv6_address> held{};
};

class ip_network;
namespace detail
{
constexpr std::optional<ip_network> ip_network_of(const ip_address &address, std::uint64_t length) noexcept;
}

/// A network of IPv4 or of IPv6, such as `192.0.2.0/24`: an address and the count of its first bits that each
/// address of the network has. It is `0.0.0.0/32` until something sets it. In a message it is the prefix of
/// RFC 9164, section 3.1.2, behind tag 52 or 54. A read also takes a single address, as the network that
/// holds only this address. `cbor::schema` does not take it.
class ip_network
{
  public:
    constexpr ip_network() noexcept = default;
    /// The network that holds only `address`.
    constexpr explicit ip_network(const ip_address &address) noexcept
        : first{address}, bits{greatest_prefix_length(address)}
    {
    }
    /// It throws `std::invalid_argument` where `prefix_length` is greater than 32 or 128, or where `address`
    /// has a bit behind the prefix, such as `192.0.2.7` with 24.
    constexpr ip_network(const ip_address &address, std::uint8_t prefix_length)
        : first{address}, bits{prefix_length}
    {
        if (!detail::ip_network_of(address, prefix_length)) [[unlikely]]
            detail::throw_invalid_argument(detail::prefix_is_no_network);
    }
    /// The first address of the network.
    constexpr const ip_address &address() const & noexcept CBOR_LIFETIMEBOUND { return first; }
    constexpr ip_address address() const && noexcept { return first; }
    constexpr std::uint8_t prefix_length() const noexcept { return bits; }
    /// Says whether `address` is in this network. No network of IPv4 holds an address of IPv6, also not one
    /// that stands for an address of IPv4, such as `::ffff:192.0.2.1`.
    constexpr bool contains(const ip_address &address) const noexcept
    {
        std::size_t bits_left = bits;
        return address.is_v6() == first.is_v6() &&
               std::ranges::equal(address.octets(), first.octets(), [&bits_left](std::byte a, std::byte b) {
                   const std::byte behind_the_prefix = detail::bits_behind_the_prefix(bits_left);
                   bits_left -= std::min(bits_left, detail::bits_of_an_octet);
                   return ((a ^ b) & ~behind_the_prefix) == std::byte{};
               });
    }
    constexpr auto operator<=>(const ip_network &) const noexcept = default;

  private:
    friend constexpr std::optional<ip_network> detail::ip_network_of(const ip_address &address,
                                                                     std::uint64_t length) noexcept;
    static constexpr std::uint8_t greatest_prefix_length(const ip_address &address) noexcept
    {
        return static_cast<std::uint8_t>(address.octets().size() * detail::bits_of_an_octet);
    }
    ip_address first;
    std::uint8_t bits = detail::bytes_of_an_ipv4_address * detail::bits_of_an_octet;
};

namespace detail
{

template <>
inline constexpr std::array<std::uint64_t, 2> tags_of_its_own<ip_address>{tag_of_ipv4, tag_of_ipv6};
template <>
inline constexpr std::array<std::uint64_t, 2> tags_of_its_own<ip_network>{tag_of_ipv4, tag_of_ipv6};

constexpr bool goes_on_with_a_dot_and_a_digit(characters_to_read text) noexcept
{
    return text.takes('.') && !text.is_at_the_end() && is_a_decimal_digit(text.remaining().front());
}

constexpr std::optional<ip_network> ip_network_of(const ip_address &address, std::uint64_t length) noexcept
{
    ip_network network{address};
    if (length > network.bits || !every_bit_behind_the_prefix_is_zero(address.octets(), length)) [[unlikely]]
        return std::nullopt;
    network.bits = static_cast<std::uint8_t>(length);
    return network;
}

constexpr bool takes_the_ipv4_address(characters_to_read &text, std::span<std::byte> octets) noexcept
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
    return !goes_on_with_a_dot_and_a_digit(text);
}

constexpr bool takes_the_ipv6_address(characters_to_read &text,
                                      std::span<std::byte, bytes_of_an_ipv6_address> octets) noexcept
{
    constexpr std::size_t greatest_count_of_digits = 4;
    const auto is_at_a_group = [](const characters_to_read &here) {
        return !here.is_at_the_end() && is_a_hexadecimal_digit(here.remaining().front());
    };
    std::span<std::byte> room = octets;
    std::optional<std::size_t> place_of_the_zeros;
    if (text.takes("::"))
        place_of_the_zeros = 0;
    while (is_at_a_group(text)) {
        characters_to_read behind_the_group = text;
        const std::string_view digits = behind_the_group.take_while(is_a_hexadecimal_digit);
        if (goes_on_with_a_dot_and_a_digit(behind_the_group)) {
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
            continue;
        }
        characters_to_read behind_the_colon = text;
        if (!behind_the_colon.takes(':') || !is_at_a_group(behind_the_colon))
            break;
        text = behind_the_colon;
    }
    if (!place_of_the_zeros)
        return room.empty();
    const std::span<std::byte> behind = std::span<std::byte>{octets}.subspan(*place_of_the_zeros);
    std::ranges::rotate(behind, std::ranges::prev(behind.end(), std::ranges::ssize(room)));
    return !room.empty();
}

constexpr std::optional<ip_address> take_the_ip_address(characters_to_read &text) noexcept
{
    characters_to_read behind_the_digits = text;
    behind_the_digits.take_while(is_a_hexadecimal_digit);
    if (behind_the_digits.is_at(':')) {
        std::array<std::byte, bytes_of_an_ipv6_address> octets{};
        if (!takes_the_ipv6_address(text, octets) || is_at_a_word(text)) [[unlikely]]
            return std::nullopt;
        return ip_address{octets};
    }
    std::array<std::byte, bytes_of_an_ipv4_address> octets{};
    if (!takes_the_ipv4_address(text, octets) || is_at_a_word(text)) [[unlikely]]
        return std::nullopt;
    return ip_address{octets};
}

constexpr std::optional<ip_network> take_the_ip_network(characters_to_read &text) noexcept
{
    const std::optional<ip_address> address = take_the_ip_address(text);
    if (!address) [[unlikely]]
        return std::nullopt;
    characters_to_read behind_the_slash = text;
    if (!behind_the_slash.takes('/') || behind_the_slash.is_at_the_end() ||
        !is_a_decimal_digit(behind_the_slash.remaining().front()))
        return ip_network{*address};
    text = behind_the_slash;
    const auto length = text.take_the_number_without_leading_zeros<std::uint8_t>();
    if (!length || is_at_a_word(text) || goes_on_with_a_dot_and_a_digit(text)) [[unlikely]]
        return std::nullopt;
    return ip_network_of(*address, *length);
}

template <byte B, class Report>
constexpr cursor<B> read_the_tag_of_ip(cursor<B> at, std::size_t &size_of_the_address,
                                       std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t place_of_the_tag = place_in(encoded, at);
    head tag{};
    at = read_head_or_report(std::move(at), tag, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (tag.major != major_type::tag || (tag.argument != tag_of_ipv4 && tag.argument != tag_of_ipv6))
        [[unlikely]] {
        report(errc::incorrect_type, place_of_the_tag);
        return {};
    }
    size_of_the_address = tag.argument == tag_of_ipv4 ? bytes_of_an_ipv4_address : bytes_of_an_ipv6_address;
    return at;
}

struct octets_of_a_message {
    std::array<std::byte, bytes_of_an_ipv6_address> octets{};
    std::size_t count = 0;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{octets}.first(count); }
    constexpr ip_address address(std::size_t size) const noexcept
    {
        if (size == bytes_of_an_ipv6_address)
            return ip_address{octets};
        std::array<std::byte, bytes_of_an_ipv4_address> of_ipv4{};
        std::ranges::copy(std::span{octets}.first<bytes_of_an_ipv4_address>(), of_ipv4.begin());
        return ip_address{of_ipv4};
    }
};

template <byte B, class Report>
constexpr cursor<B> read_the_octets(cursor<B> behind_the_head, const head &found, octets_of_a_message &read,
                                    std::size_t place_of_the_head, std::span<const B> encoded,
                                    Report &report) noexcept
{
    if (found.major != major_type::byte_string) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_head);
        return {};
    }
    if (found.argument > read.octets.size()) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_head);
        return {};
    }
    const front_and_rest<B> content = split_at(std::move(behind_the_head), found.argument);
    if (!content.rest()) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    copy_as<std::byte, B>(content.front(), read.octets);
    read.count = content.front().size();
    return content.rest();
}

template <byte B, class Report>
constexpr cursor<B> read_or_report(cursor<B> at, ip_address &value, std::span<const B> encoded,
                                   Report &report) noexcept
{
    std::size_t size = 0;
    at = read_the_tag_of_ip(std::move(at), size, encoded, report);
    if (!at) [[unlikely]]
        return {};
    const std::size_t place_of_the_content = place_in(encoded, at);
    head found{};
    octets_of_a_message read;
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    at = read_the_octets(std::move(at), found, read, place_of_the_content, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (read.count != size) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_content);
        return {};
    }
    value = read.address(size);
    return at;
}

template <byte B, class Report>
constexpr cursor<B> read_or_report(cursor<B> at, ip_network &value, std::span<const B> encoded,
                                   Report &report) noexcept
{
    std::size_t size = 0;
    at = read_the_tag_of_ip(std::move(at), size, encoded, report);
    if (!at) [[unlikely]]
        return {};
    const std::size_t place_of_the_content = place_in(encoded, at);
    head found{};
    at = read_head_or_report(std::move(at), found, encoded, report);
    if (!at) [[unlikely]]
        return {};
    const bool has_a_length = found.major == major_type::array && found.argument == items_of_a_prefix;
    std::uint64_t length = size * bits_of_an_octet;
    if (has_a_length) {
        head of_the_length{};
        const std::size_t place_of_the_length = place_in(encoded, at);
        at = read_head_or_report(std::move(at), of_the_length, encoded, report);
        if (!at) [[unlikely]]
            return {};
        if (of_the_length.major != major_type::unsigned_integer || of_the_length.argument > length)
            [[unlikely]] {
            report(of_the_length.major == major_type::unsigned_integer ? errc::result_out_of_range
                                                                       : errc::incorrect_type,
                   place_of_the_length);
            return {};
        }
        length = of_the_length.argument;
    }
    const std::size_t place_of_the_octets = has_a_length ? place_in(encoded, at) : place_of_the_content;
    if (has_a_length) {
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
    }
    octets_of_a_message read;
    at = read_the_octets(std::move(at), found, read, place_of_the_octets, encoded, report);
    if (!at) [[unlikely]]
        return {};
    const bool has_its_size =
        has_a_length ? read.count <= size && (read.count == 0 || read.used().back() != std::byte{})
                     : read.count == size;
    const std::optional<ip_network> network =
        has_its_size ? ip_network_of(read.address(size), length) : std::nullopt;
    if (!network) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_octets);
        return {};
    }
    value = *network;
    return at;
}

constexpr std::uint64_t tag_of_the_address(const ip_address &address) noexcept
{
    return address.is_v4() ? tag_of_ipv4 : tag_of_ipv6;
}

constexpr std::span<const std::byte>
octets_of_the_prefix(const ip_network &network CBOR_LIFETIMEBOUND) noexcept
{
    const std::span<const std::byte> octets = network.address().octets();
    const auto zeros_at_the_end = octets | std::views::reverse | std::views::take_while([](std::byte octet) {
                                      return octet == std::byte{};
                                  });
    return octets.first(octets.size() - static_cast<std::size_t>(std::ranges::distance(zeros_at_the_end)));
}

template <class S> constexpr void append(S &sink, const ip_address &value)
{
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_the_address(value)));
    sink.put_head(head_in_shortest_form(major_type::byte_string, value.octets().size()));
    sink.put(value.octets());
}

template <class S> constexpr void append(S &sink, const ip_network &value)
{
    const std::span<const std::byte> octets = octets_of_the_prefix(value);
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_the_address(value.address())));
    sink.put_head(head_in_shortest_form(major_type::array, items_of_a_prefix));
    sink.put_head(head_in_shortest_form(major_type::unsigned_integer, value.prefix_length()));
    sink.put_head(head_in_shortest_form(major_type::byte_string, octets.size()));
    sink.put(octets);
}

} // namespace detail

/// Reads the address at the start of `text` into `value`, as `std::from_chars` reads a number. After a
/// success, `offset` is the count of characters that the address took: 9 for `192.0.2.7:80`, for `192.0.2.7.`
/// and for `192.0.2.0/24`, and 7 for `fe80::1%eth0`, so the caller sees what follows. A letter, a digit or an
/// underscore directly behind the address is an error, and so are a dot and a digit, as in `1.2.3.4.5`, a
/// leading zero, as in `192.0.2.07`, and a blank or a bracket in front of it. For `[2001:db8::1]:443` the
/// caller gives the text behind the bracket. In `2001:db8::1:443` nothing says that 443 is a port, so it is
/// the last group of the address (RFC 5952, section 6). After an error, `ec` is `errc::invalid_argument` and
/// `value` is `ip_address{}`.
constexpr const decode_result from_chars(std::string_view text, ip_address &value) noexcept
{
    detail::characters_to_read rest{text};
    const std::optional<ip_address> found = detail::take_the_ip_address(rest);
    value = found.value_or(ip_address{});
    if (!found) [[unlikely]]
        return {0, errc::invalid_argument};
    return {text.size() - rest.remaining().size(), errc{}};
}

/// Reads the network at the start of `text` into `value`, such as `192.0.2.0/24`. An address with no slash
/// and digit behind it is the network that holds only this address. The rules of the `from_chars` of an
/// address hold here too, and a prefix that is longer than the address or an address with a bit behind the
/// prefix, such as `192.0.2.7/24`, is an error. After an error, `ec` is `errc::invalid_argument` and `value`
/// is `ip_network{}`.
constexpr const decode_result from_chars(std::string_view text, ip_network &value) noexcept
{
    detail::characters_to_read rest{text};
    const std::optional<ip_network> found = detail::take_the_ip_network(rest);
    value = found.value_or(ip_network{});
    if (!found) [[unlikely]]
        return {0, errc::invalid_argument};
    return {text.size() - rest.remaining().size(), errc{}};
}

} // namespace cbor

#endif
