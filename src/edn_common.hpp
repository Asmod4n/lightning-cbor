// What the reader and the writer of the diagnostic notation share.
#ifndef CBOR_SRC_EDN_COMMON_HPP
#define CBOR_SRC_EDN_COMMON_HPP

#include <cbor/detail/cursor_of_a_text.hpp>

#include <cstddef>

namespace cbor::detail::edn
{

inline constexpr std::size_t open_brackets_of_a_simple_value = 1;
inline constexpr std::size_t greatest_depth_that_can_be_read =
    greatest_count_of_open_containers + open_brackets_of_a_simple_value;
inline constexpr std::size_t greatest_count_of_backquotes = 8;

} // namespace cbor::detail::edn

#endif
