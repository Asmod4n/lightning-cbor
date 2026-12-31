// What the reader and the writer of the diagnostic notation share.
#ifndef CBOR_SRC_EDN_COMMON_HPP
#define CBOR_SRC_EDN_COMMON_HPP

#include <cstddef>

namespace cbor::detail::edn
{

inline constexpr std::size_t greatest_count_of_open_containers = 128;
inline constexpr std::size_t greatest_count_of_backquotes = 8;

} // namespace cbor::detail::edn

#endif
