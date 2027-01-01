// What the reader and the writer of the diagnostic notation share.
#ifndef CBOR_SRC_EDN_COMMON_HPP
#define CBOR_SRC_EDN_COMMON_HPP

#include <cbor/detail/cursor_of_a_text.hpp>
#include <cbor/edn.hpp>

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace cbor::detail::edn
{

inline constexpr std::size_t open_brackets_of_a_simple_value = 1;
inline constexpr std::size_t greatest_depth_that_can_be_read =
    greatest_count_of_open_containers + open_brackets_of_a_simple_value;
inline constexpr std::size_t greatest_count_of_backquotes = 8;

template <byte_of_a_message B>
std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<B> &message,
                                                                  std::string_view text);
extern template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<std::byte> &,
                                                                                  std::string_view);
extern template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<char> &,
                                                                                  std::string_view);

} // namespace cbor::detail::edn

#endif
