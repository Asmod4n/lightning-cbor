// cbor::diagnose: a data item as text in the diagnostic notation of CBOR (EDN), which its draft now calls
// CDN. https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29
#ifndef CBOR_EDN_HPP
#define CBOR_EDN_HPP

#include "detail/bytes.hpp"
#include "error.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace cbor
{

namespace detail::edn
{

decode_result append_the_first_data_item(std::string &text, std::span<const std::byte> encoded);

} // namespace detail::edn

/// Appends the first data item of `encoded` to `text` in the diagnostic notation of CBOR (EDN), and reads no
/// byte after the item. After a success, the offset is the count of bytes that the item took. After an error,
/// the offset is the place of the error in `encoded`, and `text` holds what it held before; the same holds
/// after an exception. A floating-point number always has a point, such as `5.0`, so it is told apart from an
/// integer. A byte string is `h'...'`, a NaN with a payload is `float'...'`, and a tag is its number before
/// the content in parentheses. A bignum that fits 128 bits is a decimal number, and in a build `WITH_GMP` a
/// bignum of any size is one; every other bignum is `2(h'...')` or `3(h'...')`. A key that a map holds twice
/// is written twice. A text that is not UTF-8 is `errc::invalid_utf8`, and more than 128 arrays, maps and
/// tags inside each other are `errc::nested_too_deep`. It throws `std::invalid_argument` where `encoded` lies
/// in `text`.
template <range_of_bytes R> const decode_result diagnose(std::string &text, const R &encoded)
{
    return detail::edn::append_the_first_data_item(text,
                                                   detail::view_as<std::byte>(detail::bytes_of(encoded)));
}

} // namespace cbor

#endif
