// cbor::doc_end: the end of the first data item of the bytes, where the next item of a CBOR sequence starts
// (RFC 8742, section 2).
// https://www.rfc-editor.org/rfc/rfc8742
#ifndef CBOR_DOC_END_HPP
#define CBOR_DOC_END_HPP

#include "detail/bytes.hpp"
#include "detail/skip.hpp"

namespace cbor
{

/// Gives the count of bytes of the first data item of `encoded`, after a check that the item is well-formed
/// (RFC 8949, section 3 and Appendix F). The bytes after the item do not change the result. After an error,
/// the offset is the place of the error.
template <range_of_bytes R> constexpr const decode_result doc_end(const R &encoded) noexcept
{
    const auto bytes = detail::bytes_of(encoded);
    detail::report_of_the_error report;
    const auto end = detail::skip_data_items(detail::start_at(bytes), 1, bytes, report);
    if (!end) [[unlikely]]
        return report.found;
    return {bytes.size() - end.remaining(), errc{}};
}

} // namespace cbor

#endif
