// The octets of an address of IPv4 or IPv6 in text (RFC 4291, section 2.2). C++ has no function for this, and
// inet_pton of POSIX does not run at compile time. So this is a fork of inet_pton of FreeBSD in C++ as
// constexpr. It follows each change there. The commit that it stands at:
// https://cgit.freebsd.org/src/tree/lib/libc/inet/inet_pton.c?id=dc36d6f9bb1753f3808552f3afd30eda9a7b206a
//
// Copyright (c) 2004 by Internet Systems Consortium, Inc. ("ISC")
// Copyright (c) 1996,1999 by Internet Software Consortium.
//
// Permission to use, copy, modify, and distribute this software for any purpose with or without fee is hereby
// granted, provided that the above copyright notice and this permission notice appear in all copies.
//
// THE SOFTWARE IS PROVIDED "AS IS" AND ISC DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING
// ALL IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS.  IN NO EVENT SHALL ISC BE LIABLE FOR ANY SPECIAL,
// DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR
// PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
// CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
#ifndef CBOR_DETAIL_INET_PTON_HPP
#define CBOR_DETAIL_INET_PTON_HPP

#include "access.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace cbor::detail
{

inline constexpr std::size_t bytes_of_an_ipv4_address = 4;
inline constexpr std::size_t bytes_of_an_ipv6_address = 16;
inline constexpr std::size_t bits_of_an_octet = std::numeric_limits<unsigned char>::digits;

constexpr std::optional<std::array<std::byte, bytes_of_an_ipv4_address>>
inet_pton4(std::string_view src) noexcept
{
    constexpr std::string_view digits = "0123456789";
    constexpr std::size_t greatest_octet = std::numeric_limits<unsigned char>::max();
    std::array<std::byte, bytes_of_an_ipv4_address> octets{};
    std::size_t count_of_octets = 0;
    std::size_t octet = 0;
    bool saw_digit = false;
    for (const char ch : src) {
        const std::size_t digit = digits.find(ch);
        if (digit != std::string_view::npos) {
            if (saw_digit && octet == 0) [[unlikely]]
                return std::nullopt;
            octet = octet * digits.size() + digit;
            if (octet > greatest_octet) [[unlikely]]
                return std::nullopt;
            if (!saw_digit) {
                if (count_of_octets == octets.size()) [[unlikely]]
                    return std::nullopt;
                ++count_of_octets;
                saw_digit = true;
            }
            element_at(octets, count_of_octets - 1) = static_cast<std::byte>(octet);
        } else if (ch == '.' && saw_digit && count_of_octets < octets.size()) {
            octet = 0;
            saw_digit = false;
        } else [[unlikely]] {
            return std::nullopt;
        }
    }
    if (count_of_octets < octets.size()) [[unlikely]]
        return std::nullopt;
    return octets;
}

constexpr std::optional<std::array<std::byte, bytes_of_an_ipv6_address>>
inet_pton6(std::string_view src) noexcept
{
    constexpr std::string_view xdigits_l = "0123456789abcdef";
    constexpr std::string_view xdigits_u = "0123456789ABCDEF";
    constexpr std::size_t greatest_count_of_xdigits = 4;
    std::array<std::byte, bytes_of_an_ipv6_address> octets{};
    std::span<std::byte> room{octets};
    std::optional<std::size_t> place_of_the_double_colon;
    std::size_t seen_xdigits = 0;
    std::size_t val = 0;
    const auto put_the_group = [&room, &val, &seen_xdigits]() noexcept {
        constexpr std::size_t octets_of_a_group = 2;
        if (room.size() < octets_of_a_group) [[unlikely]]
            return false;
        room.front() = static_cast<std::byte>(val >> bits_of_an_octet);
        room.subspan(1).front() = static_cast<std::byte>(val);
        room = room.subspan(octets_of_a_group);
        seen_xdigits = 0;
        val = 0;
        return true;
    };
    if (src.starts_with(':')) {
        src.remove_prefix(1);
        if (!src.starts_with(':')) [[unlikely]]
            return std::nullopt;
    }
    std::string_view curtok = src;
    while (!src.empty()) {
        const char ch = src.front();
        src.remove_prefix(1);
        const std::size_t digit = std::min(xdigits_l.find(ch), xdigits_u.find(ch));
        if (digit != std::string_view::npos) {
            val = val * xdigits_l.size() + digit;
            if (++seen_xdigits > greatest_count_of_xdigits) [[unlikely]]
                return std::nullopt;
            continue;
        }
        if (ch == ':') {
            curtok = src;
            if (seen_xdigits == 0) {
                if (place_of_the_double_colon) [[unlikely]]
                    return std::nullopt;
                place_of_the_double_colon = octets.size() - room.size();
                continue;
            }
            if (src.empty() || !put_the_group()) [[unlikely]]
                return std::nullopt;
            continue;
        }
        const auto of_ipv4 = ch == '.' ? inet_pton4(curtok) : std::nullopt;
        if (!of_ipv4 || room.size() < of_ipv4->size()) [[unlikely]]
            return std::nullopt;
        std::ranges::copy(*of_ipv4, room.begin());
        room = room.subspan(of_ipv4->size());
        seen_xdigits = 0;
        break;
    }
    if (seen_xdigits > 0 && !put_the_group()) [[unlikely]]
        return std::nullopt;
    if (place_of_the_double_colon.has_value() == room.empty()) [[unlikely]]
        return std::nullopt;
    if (place_of_the_double_colon) {
        const std::span<std::byte> behind = std::span<std::byte>{octets}.subspan(*place_of_the_double_colon);
        std::ranges::rotate(behind, std::ranges::prev(behind.end(), std::ranges::ssize(room)));
    }
    return octets;
}

} // namespace cbor::detail

#endif
