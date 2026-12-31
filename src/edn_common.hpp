// What the reader and the writer of the diagnostic notation share.
#ifndef CBOR_SRC_EDN_COMMON_HPP
#define CBOR_SRC_EDN_COMMON_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <span>

namespace cbor::detail::edn
{

inline constexpr std::size_t greatest_count_of_open_containers = 128;
inline constexpr std::size_t open_brackets_of_a_simple_value = 1;
inline constexpr std::size_t greatest_depth_that_can_be_read =
    greatest_count_of_open_containers + open_brackets_of_a_simple_value;
inline constexpr std::size_t greatest_count_of_backquotes = 8;

inline bool the_two_overlap(std::span<const char> a, std::span<const char> b) noexcept
{
    const std::less<const char *> stands_before;
    return !a.empty() && stands_before(std::to_address(a.begin()), std::to_address(b.end())) &&
           stands_before(std::to_address(b.begin()), std::to_address(a.end()));
}

} // namespace cbor::detail::edn

#endif
