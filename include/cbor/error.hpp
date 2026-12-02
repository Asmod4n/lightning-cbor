// The error codes and the result objects of every public call.
#ifndef CBOR_ERROR_HPP
#define CBOR_ERROR_HPP

#include <cstddef>
#include <cstdint>

namespace cbor
{

/// The kind of an error. The value zero means that no error happened.
enum class errc : std::uint8_t {
    not_well_formed = 1,
    unexpected_end,
    incorrect_type,
    value_out_of_range,
    indefinite_length,
    duplicate_key,
    path_not_found,
    key_not_found,
    output_too_small,
    message_too_large,
    invalid_utf8,
};

/// What a decode gives back. It is tested as a named object: `auto r = decode(...); if (!r)`.
struct [[nodiscard]] decode_result {
    /// After a success, the count of bytes that the data item took. After an error, the place of the error.
    std::size_t offset;
    cbor::errc ec;
    constexpr explicit operator bool() const & noexcept { return ec == cbor::errc{}; }
    explicit operator bool() const && = delete;
};

/// What an encode into a fixed destination gives back. It is tested as a named object.
struct [[nodiscard]] encode_result {
    /// The count of bytes that were written.
    std::size_t size;
    cbor::errc ec;
    constexpr explicit operator bool() const & noexcept { return ec == cbor::errc{}; }
    explicit operator bool() const && = delete;
};

}

#endif
