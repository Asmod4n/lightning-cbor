// The address of a text, by the C function of POSIX that reads it.
// https://pubs.opengroup.org/onlinepubs/9799919799/functions/inet_ntop.html
#include <cbor/ip.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

namespace cbor::detail
{

constexpr bool can_be_an_ip_address(std::string_view characters) noexcept
{
    constexpr std::size_t greatest_count_of_characters = INET6_ADDRSTRLEN - 1;
    return characters.size() <= greatest_count_of_characters &&
           std::ranges::all_of(characters, is_a_character_of_an_ip_address);
}

std::optional<ip_address> ip_address_of(std::string_view characters) noexcept
{
    if (!can_be_an_ip_address(characters)) [[unlikely]]
        return std::nullopt;
    std::array<char, INET6_ADDRSTRLEN> with_a_null_at_the_end{};
    std::ranges::copy(characters, with_a_null_at_the_end.begin());
    const auto address_of = [&with_a_null_at_the_end]<std::size_t Size>(
                                int family, std::array<std::byte, Size> octets) -> std::optional<ip_address> {
        constexpr int is_an_address = 1;
        if (::inet_pton(family, with_a_null_at_the_end.data(), octets.data()) != is_an_address) [[unlikely]]
            return std::nullopt;
        return ip_address{octets};
    };
    return characters.contains(':') ? address_of(AF_INET6, std::array<std::byte, bytes_of_an_ipv6_address>{})
                                    : address_of(AF_INET, std::array<std::byte, bytes_of_an_ipv4_address>{});
}

} // namespace cbor::detail
