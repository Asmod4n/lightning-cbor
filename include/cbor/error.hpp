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
    result_out_of_range,
    indefinite_length,
    duplicate_key,
    path_not_found,
    key_not_found,
    value_too_large,
    invalid_utf8,
    nested_too_deep,
    /// A read of `cbor::structs` found tag 28 or 29 where the C++ type takes no such tag. With these tags a
    /// message marks a value as shared and refers to it again. This library does not read shared values:
    /// there is no design for them yet that has not too many disadvantages.
    shared_value_not_supported,
    /// The text of a path that the program gives at run time is no path that `at_path` reads. The offset is a
    /// place in the text of the path.
    not_valid_path,
    /// The text that `parse_edn` reads is no diagnostic notation. The offset is a place in the text.
    not_valid_edn,
};

/// What a decode gives back. It is tested as a named object: `auto r = decode(...); if (!r)`.
struct [[nodiscard]] decode_result {
    /// After a success, the count of bytes that the data item took. After an error, the place of the error.
    std::size_t offset;
    cbor::errc ec;
    constexpr explicit operator bool() const & noexcept { return ec == cbor::errc{}; }
    explicit operator bool() const && = delete;
};

/// What an encode gives back. It is tested as a named object. An encode into a fixed destination is
/// `[[nodiscard]]`, because only that encode gives an error as a value.
struct encode_result {
    /// After a success, the place in the destination where the written data item ends: after an encode into a
    /// `std::vector`, the size of the vector. After an error, zero.
    std::size_t offset;
    cbor::errc ec;
    constexpr explicit operator bool() const & noexcept { return ec == cbor::errc{}; }
    explicit operator bool() const && = delete;
};

} // namespace cbor

#endif
