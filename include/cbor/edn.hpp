// cbor::parse_edn and cbor::diagnose: a data item from text and as text, in the diagnostic notation of CBOR
// (EDN), which its draft now calls CDN. A JSON text of RFC 7493 is such a text, too.
// https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29
#ifndef CBOR_EDN_HPP
#define CBOR_EDN_HPP

#include "detail/bytes.hpp"
#include "error.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cbor
{

namespace detail::edn
{

decode_result append_the_first_data_item(std::string &text, std::span<const std::byte> encoded);
decode_result append_the_items_of_the_text(std::vector<std::byte> &message, std::string_view text);

} // namespace detail::edn

/// Reads a `text` in JSON or in the diagnostic notation of CBOR (EDN) and appends each of its items to
/// `message` as one CBOR data item, which `decode` and `at_path` of `cbor::structs` read. The items stand one
/// after the other, with blank space or a comma between them, such as a log with one JSON object in each
/// line; `decode` reads the first, and its offset is the place of the next. A `text` with no item appends
/// nothing. A number with a point or an exponent is a floating-point number, and every other number is an
/// integer. An integer has at most 128 bits, or 64 bits where the compiler has no integer of 128 bits, and in
/// a build `WITH_GMP` any size. The prefixes `h`, `b64`, `t1`, `b1`, `float`, `dt` and `ip` are read; every
/// other prefix is `errc::not_valid_edn`, and so are `...` in `h`, the deprecated `(_ ...)` and `""_`, and a
/// `b64` whose last digit has bits that no byte takes.
///
/// `dt'2026-12-30T16:00:00Z'` is the count of seconds since 1970, an integer, or a floating-point number
/// where the text has a fraction; the text can end with an offset such as `+01:00`. The second 60 is read at
/// the end of each month and is the second that follows, because this count has no leap seconds.
/// `ip'192.0.2.42'` and `ip'2001:db8::1'` are the bytes of the address, and `ip'192.0.2.0/24'` is the length
/// of the prefix and the bytes of the network. A network with a bit behind its prefix, such as
/// `192.0.2.42/24`, is `errc::not_valid_edn`; an address with a prefix is `52([ip'192.0.2.42', 24])`. `DT`
/// and `IP` put the tag of the time or of the address before the value.
///
/// An encoding indicator such as `_1` is passed, and `message` holds each
/// item in its shortest form, except that `float` keeps the width of its bytes. A key that stands twice is
/// written twice, and `decode` finds it. After a success, the offset is the size of `text`. After an error,
/// the offset is the place of the error in `text`, and `message` holds what it held before; the same holds
/// after an exception. A text that ends where more must follow is `errc::unexpected_end`, and one that ends
/// inside a word is `errc::not_valid_edn`. A number that is too large, or too close to zero for a `double`,
/// is `errc::result_out_of_range`, and more than 128 arrays, maps, tags and `<<` inside each other are
/// `errc::nested_too_deep`. It throws `std::invalid_argument` where `text` lies in `message`.
inline const decode_result parse_edn(std::vector<std::byte> &message, std::string_view text)
{
    return detail::edn::append_the_items_of_the_text(message, text);
}

/// Appends the first data item of `encoded` to `text` in the diagnostic notation of CBOR (EDN), and reads no
/// byte after the item. After a success, the offset is the count of bytes that the item took. After an error,
/// the offset is the place of the error in `encoded`, and `text` holds what it held before; the same holds
/// after an exception. A floating-point number always has a point, such as `5.0`, so it is told apart from an
/// integer. A byte string that is UTF-8 is `'...'`, and every other one is `h'...'`. One that holds a control
/// character other than a tab and the ends of a line, and one that is the content of a tag, is always
/// `h'...'`. A NaN with a payload is `float'...'`, and a tag is its number before the content in parentheses.
/// A time of tag 1 in the years 0000 to 9999 is `DT'...'`. The base time of an extended time in UTC (tag
/// 1001) and of the start and the end of a period (tag 1003) is `dt'...'`. An address or a network of tag 52
/// or 54 is `IP'...'`. `parse_edn` reads the same item from each of them. A bignum that fits 128 bits is a
/// decimal number, and in a build `WITH_GMP` a bignum of any size is one; every other bignum is `2(h'...')`
/// or `3(h'...')`. A key that a map holds twice is written twice. A text that is not UTF-8 is
/// `errc::invalid_utf8`, and more than 128 arrays, maps and tags inside each other are
/// `errc::nested_too_deep`. It throws `std::invalid_argument` where `encoded` lies in `text`.
template <range_of_bytes R> const decode_result diagnose(std::string &text, const R &encoded)
{
    return detail::edn::append_the_first_data_item(text,
                                                   detail::view_as<std::byte>(detail::bytes_of(encoded)));
}

} // namespace cbor

#endif
