// cbor::parse_edn and cbor::diagnose: a data item from text and as text, in the diagnostic notation of CBOR
// (EDN), which its draft now calls CDN. A JSON text of RFC 7493 is such a text, too.
// https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29
#ifndef CBOR_EDN_HPP
#define CBOR_EDN_HPP

#include "detail/bytes.hpp"
#include "error.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory_resource>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor
{

namespace detail::edn
{

decode_result append_the_first_data_item(std::string &text, std::span<const std::byte> encoded);

template <class B>
concept byte_of_a_message = std::same_as<B, std::byte> || std::same_as<B, char>;

template <byte_of_a_message B>
decode_result append_the_items_of_the_text(std::vector<B> &message, std::string_view text);
extern template decode_result append_the_items_of_the_text(std::vector<std::byte> &, std::string_view);
extern template decode_result append_the_items_of_the_text(std::vector<char> &, std::string_view);

enum class separator_of_the_items : std::uint8_t { is_complete, is_a_blank, is_missing };

struct end_of_the_items {
    decode_result result;
    separator_of_the_items before_the_next;
};
template <byte_of_a_message B>
end_of_the_items append_the_items_up_to_a_fault(std::vector<B> &message, std::string_view text,
                                                separator_of_the_items before);
extern template end_of_the_items append_the_items_up_to_a_fault(std::vector<std::byte> &, std::string_view,
                                                                separator_of_the_items);
extern template end_of_the_items append_the_items_up_to_a_fault(std::vector<char> &, std::string_view,
                                                                separator_of_the_items);

enum class token_of_the_stream : std::uint8_t {
    none,
    word,
    string,
    escape,
    raw_string_delimiter,
    raw_string,
    slash,
    slash_comment,
    star_comment,
    star_in_a_comment,
    line_comment,
    less_than,
    greater_than,
    fault
};

struct place_in_the_notation {
    std::size_t depth = 0;
    std::size_t width_of_the_delimiter = 0;
    std::size_t count_of_backquotes = 0;
    token_of_the_stream token = token_of_the_stream::none;
    char quote = '"';
};

template <class R>
concept range_of_characters =
    std::ranges::contiguous_range<R> &&
    (byte<std::ranges::range_value_t<R>> || std::same_as<std::ranges::range_value_t<R>, char8_t>) &&
    std::constructible_from<std::span<const std::ranges::range_value_t<R>>, R &>;

template <class R>
concept text_of_the_notation =
    range_of_characters<const R> || std::convertible_to<const R &, std::string_view> ||
    std::convertible_to<const R &, std::u8string_view>;

template <class R>
concept array_that_can_be_written =
    std::is_array_v<std::remove_reference_t<R>> && !std::is_const_v<std::remove_reference_t<R>>;

template <class R>
concept block_of_a_stream = !array_that_can_be_written<R> && text_of_the_notation<std::remove_reference_t<R>>;

template <text_of_the_notation R> constexpr std::string_view characters_of(const R &text) noexcept
{
    if constexpr (std::is_array_v<R> && std::convertible_to<const R &, std::string_view>)
        return std::string_view{static_cast<const char *>(text)};
    else if constexpr (std::convertible_to<const R &, std::string_view>)
        return text;
    else if constexpr (std::is_array_v<R> && std::convertible_to<const R &, std::u8string_view>)
        return characters_of(std::u8string_view{static_cast<const char8_t *>(text)});
    else if constexpr (std::convertible_to<const R &, std::u8string_view> &&
                       !std::same_as<R, std::u8string_view>)
        return characters_of<std::u8string_view>(text);
    else
        return std::string_view{view_as<char>(std::span<const std::ranges::range_value_t<const R>>{text})};
}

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
/// `errc::nested_too_deep`. It throws `std::invalid_argument` where `text` lies in `message`, and
/// `std::bad_alloc` where there is no more memory: the program catches it, or the process ends. `message` is
/// a `std::vector` of `std::byte` or of `char`, and `text` is a string, a view, a literal or a contiguous
/// range of `char`, `char8_t`, `unsigned char` or `std::byte`. An array of `char` or `char8_t` is a string of
/// C and ends with its first zero; for a buffer that is filled in part, the program gives a view of that
/// part.
template <detail::edn::byte_of_a_message B, detail::edn::text_of_the_notation R>
const decode_result parse_edn(std::vector<B> &message, const R &text)
{
    return detail::edn::append_the_items_of_the_text(message, detail::edn::characters_of(text));
}

/// Reads the texts of `parse_edn` from a stream that comes in blocks, such as a pipe or a socket. A block
/// ends at any place, also inside a number, an escape or a character of UTF-8. The parser keeps the
/// characters of the item that is still open, and it is made with the allocator for them, so a `std::pmr`
/// resource with a limit is the limit for an item, or a comment, that never ends. `write` and `finish` throw
/// `std::bad_alloc` where that resource or the allocator of the message has no more memory: the program
/// catches it, or the process ends. After an exception, the message and the parser hold what they held
/// before, so the same call can be made again.
class edn_stream_parser
{
  public:
    edn_stream_parser() = default;
    explicit edn_stream_parser(std::pmr::polymorphic_allocator<char> memory) : characters{memory} {}

    /// Appends each item that `block` makes whole to `message`. A block is a text or the bytes that a read
    /// gave, such as `std::span{buffer}.first(count)`; a whole array that can be written is refused, because
    /// it holds more than was read. An array, a map and a tag are whole with their last bracket. A number, a
    /// word and a string are whole when the next character has come, so a peer that waits for an answer ends
    /// each item with the end of a line. After an error, `message` holds the items before the fault, the
    /// offset is the place of the fault, counted from the start of the stream, and each later call gives the
    /// same error. A fault inside of an item shows when the item has its last bracket. After a success, the
    /// offset is the count of characters that were read, without those of the item that is still open.
    template <detail::edn::byte_of_a_message B, class R>
        requires detail::edn::block_of_a_stream<R>
    const decode_result write(std::vector<B> &message, R &&block)
    {
        return write_characters(message, detail::edn::characters_of(std::as_const(block)));
    }

    /// Says that the stream has ended, and appends the last item. An item that is still open is
    /// `errc::unexpected_end`. The parser is then ready for the next stream.
    template <detail::edn::byte_of_a_message B> const decode_result finish(std::vector<B> &message);

    /// Drops the open item and the error. The parser is then ready for the next stream.
    void reset() noexcept;

  private:
    template <detail::edn::byte_of_a_message B>
    decode_result write_characters(std::vector<B> &message, std::string_view block);
    template <detail::edn::byte_of_a_message B>
    decode_result read(std::vector<B> &message, std::string_view text);

    std::pmr::string characters;
    detail::edn::place_in_the_notation place;
    detail::edn::separator_of_the_items before_the_next{};
    std::size_t offset = 0;
    errc error{};
};
extern template decode_result edn_stream_parser::write_characters(std::vector<std::byte> &, std::string_view);
extern template decode_result edn_stream_parser::write_characters(std::vector<char> &, std::string_view);
extern template const decode_result edn_stream_parser::finish(std::vector<std::byte> &);
extern template const decode_result edn_stream_parser::finish(std::vector<char> &);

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
/// `errc::nested_too_deep`. It throws `std::invalid_argument` where `encoded` lies in `text`, and
/// `std::bad_alloc` where there is no more memory: the program catches it, or the process ends.
template <range_of_bytes R> const decode_result diagnose(std::string &text, const R &encoded)
{
    return detail::edn::append_the_first_data_item(text,
                                                   detail::view_as<std::byte>(detail::bytes_of(encoded)));
}

} // namespace cbor

#endif
