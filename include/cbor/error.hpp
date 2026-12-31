// The error codes and the result objects of every public call.
#ifndef CBOR_ERROR_HPP
#define CBOR_ERROR_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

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
    /// The text that `from_chars` reads does not start with such a value, as `std::errc::invalid_argument`
    /// says it for `std::from_chars`. The offset is zero. Or the text of a time or a date in a message has
    /// another form than its tag asks for.
    invalid_argument,
};

namespace detail
{

constexpr std::string_view name_and_meaning_of(errc code) noexcept
{
    if (code == errc{})
        return "no error";
    switch (code) {
    case errc::not_well_formed:
        return "not_well_formed: the bytes are not well-formed CBOR";
    case errc::unexpected_end:
        return "unexpected_end: the input ends before the item does";
    case errc::incorrect_type:
        return "incorrect_type: the item has another type than the program asks for";
    case errc::result_out_of_range:
        return "result_out_of_range: the value does not fit into the type";
    case errc::indefinite_length:
        return "indefinite_length: an item does not state its length, and this library reads no such item";
    case errc::duplicate_key:
        return "duplicate_key: a map holds a key twice, or a set holds an element twice";
    case errc::path_not_found:
        return "path_not_found: the message has no item at the path";
    case errc::key_not_found:
        return "key_not_found: a map has no key for a member of the struct";
    case errc::value_too_large:
        return "value_too_large: the item does not fit into the destination";
    case errc::invalid_utf8:
        return "invalid_utf8: a text is not UTF-8";
    case errc::nested_too_deep:
        return "nested_too_deep: the nesting is deeper than this library reads";
    case errc::shared_value_not_supported:
        return "shared_value_not_supported: the message shares a value with tag 28 or 29";
    case errc::not_valid_path:
        return "not_valid_path: the text is no path that at_path reads";
    case errc::not_valid_edn:
        return "not_valid_edn: the text is neither diagnostic notation nor JSON";
    case errc::invalid_argument:
        return "invalid_argument: the text does not start with a value of the type";
    }
    return "unknown error";
}

class error_category_of_cbor final : public std::error_category
{
  public:
    const char *name() const noexcept override { return "cbor"; }
    std::string message(int code) const override
    {
        return std::string{std::in_range<std::underlying_type_t<errc>>(code)
                               ? name_and_meaning_of(errc{static_cast<std::underlying_type_t<errc>>(code)})
                               : "unknown error"};
    }
};

} // namespace detail

/// The category of the error codes of this library, as `std::generic_category` is the one of `std::errc`. Its
/// name is "cbor".
inline const std::error_category &error_category() noexcept
{
    static const detail::error_category_of_cbor category;
    return category;
}

/// Gives `code` as a `std::error_code`, whose `message()` is the name of the error and what it means, such as
/// "path_not_found: the message has no item at the path". The text is made only by that call. A `cbor::errc`
/// also becomes a `std::error_code` by itself, as `std::io_errc` does: `throw std::system_error{r.ec}`.
inline std::error_code make_error_code(errc code) noexcept
{
    return {std::to_underlying(code), error_category()};
}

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

template <> struct std::is_error_code_enum<cbor::errc> : std::true_type {};

#endif
