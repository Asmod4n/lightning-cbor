// cbor::edn::at_path: one item of a text in JSON or in the diagnostic notation of CBOR (EDN), by a path of
// RFC 9535.
// https://www.rfc-editor.org/rfc/rfc9535#section-2
#ifndef CBOR_EDN_PATH_HPP
#define CBOR_EDN_PATH_HPP

#include "detail/allocator.hpp"
#include "detail/characters_to_read.hpp"
#include "detail/path_expression.hpp"
#include "detail/path_walk.hpp"
#include "edn.hpp"
#include "structs.hpp"

#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace cbor
{

namespace detail::edn
{

struct item_at_a_path {
    decode_result result;
    std::string_view item;
    std::span<const segment> segments_that_are_left;
    std::span<const path_argument> arguments_that_are_left;
};
decode_result error_of_the_text(std::string_view text, decode_result error_of_a_part);
item_at_a_path item_of_the_text_at(std::string_view text, std::string_view path,
                                   std::span<const segment> segments,
                                   std::span<const path_argument> arguments);

std::optional<std::string_view> plain_text_between_quotes(std::string_view item) noexcept;

constexpr bool starts_with_a_number_of_json(std::string_view item) noexcept
{
    characters_to_read text{item};
    text.takes('-');
    const bool starts_with_zero = text.is_at('0');
    const std::size_t count = text.take_while(is_a_decimal_digit).size();
    return count == 1 || (count > 1 && !starts_with_zero);
}

template <class Number> bool reads_the_whole_number(std::string_view item, Number &value) noexcept
{
    const char *const end = std::to_address(item.end());
    Number number{};
    const auto [behind, error] = std::from_chars(std::to_address(item.begin()), end, number);
    if (error != std::errc{} || behind != end)
        return false;
    value = number;
    return true;
}

template <class T>
concept has_a_usual_item = unsigned_integer<T> || signed_integer<T> || std::same_as<T, double> ||
                           boolean<T> || std::same_as<T, std::string>;

template <class T> bool reads_a_usual_item(std::string_view item, T &value)
{
    if constexpr (unsigned_integer<T> || signed_integer<T>) {
        return starts_with_a_number_of_json(item) && reads_the_whole_number(item, value);
    } else if constexpr (std::same_as<T, double>) {
        return item.find_first_of(".eE") != std::string_view::npos && starts_with_a_number_of_json(item) &&
               reads_the_whole_number(item, value);
    } else if constexpr (boolean<T>) {
        value = item == "true";
        return value || item == "false";
    } else if constexpr (std::same_as<T, std::string>) {
        const std::optional<std::string_view> content = plain_text_between_quotes(item);
        if (content)
            value.assign(*content);
        return content.has_value();
    } else {
        return false;
    }
}

template <stands_for_a_data_item T>
decode_result read_the_found_item(std::string_view text, std::string_view path, const item_at_a_path &found,
                                  T &value)
{
    const bool is_the_last_of_the_path = found.segments_that_are_left.empty();
    if (is_the_last_of_the_path && reads_a_usual_item(found.item, value))
        return found.result;
    std::vector<std::byte> message;
    const decode_result parsed = append_the_items_of_the_text(message, found.item);
    if (parsed.ec != errc{}) [[unlikely]] {
        const decode_result error = error_of_the_text(text, {found.result.offset + parsed.offset, parsed.ec});
        empty_and_keep_the_allocator(value);
        return error;
    }
    if (is_the_last_of_the_path)
        return {found.result.offset, structs::decode(message, value).ec};
    const decode_result read =
        read_at_the_path(path, found.segments_that_are_left, found.arguments_that_are_left,
                         std::span<const std::byte>{message}, value);
    const bool is_absent = read.ec == errc{} && read.offset == 0;
    return {is_absent ? 0 : found.result.offset, read.ec};
}

template <stands_for_a_data_item T>
decode_result read_the_item_at_the_path(std::string_view text, T &value, std::string_view path,
                                        std::span<const segment> segments,
                                        std::span<const path_argument> arguments)
{
    const item_at_a_path found = item_of_the_text_at(text, path, segments, arguments);
    if (found.result.ec != errc{}) [[unlikely]] {
        empty_and_keep_the_allocator(value);
        if constexpr (optional_item<T>) {
            if (found.result.ec == errc::path_not_found)
                return {0, errc{}};
        }
        return found.result;
    }
    return read_the_found_item(text, path, found, value);
}

template <stands_for_a_data_item T>
decode_result parse_the_path_and_read_the_item(std::string_view text, T &value, std::string_view path)
{
    std::array<segment, greatest_count_of_segments_at_run_time> segments{};
    reader_of_a_query reader{path, selectors_that_are_read::name_and_index};
    const fault_of_a_path fault = reader.read(segments);
    if (fault != fault_of_a_path::none) [[unlikely]] {
        empty_and_keep_the_allocator(value);
        return {reader.offset(),
                fault == fault_of_a_path::too_many_segments ? errc::nested_too_deep : errc::not_valid_path};
    }
    return read_the_item_at_the_path(text, value, path,
                                     std::span<const segment>{segments}.first(reader.count_of_segments()),
                                     std::span<const path_argument>{});
}

} // namespace detail::edn

namespace edn
{

/// Reads the one item that `path` names in a `text` in JSON or in the diagnostic notation of CBOR (EDN) into
/// `value`, and makes no CBOR message of the text: `cbor::edn::at_path<"$.user.name">(text, value)`. A `path`
/// that is not valid does not compile, and each pair of braces in it, such as in `$.users[{}].name`, takes
/// the next of `indices`. The `path` is the one of `cbor::structs::at_path`, and `value` is what
/// `cbor::structs::at_path` gives for the message that `parse_edn` makes of `text`. Where the text holds
/// several items, the path starts at the first. `text` has each type that `parse_edn` takes. A view as
/// `value` does not compile, because a text with an escape is no part of `text`.
///
/// A text that is no valid notation behind the item, or in an item that the walk passes, can still give the
/// value: of a passed item only the brackets, the strings and the comments are read, and behind the item only
/// an index from the end of an array reads on. A program that needs the whole text checked calls `parse_edn`.
/// After a success, the offset is the place of the item in `text`. After an error, it is the place of the
/// error in `text`, and `value` holds `T{}`. An item that is not there is `errc::path_not_found`; a
/// std::optional is then empty with no error, and the offset is 0. A fault in the notation gives the first
/// error that `parse_edn` finds in `text`, and the other errors are those of `cbor::structs::at_path`.
///
/// An integer, a `double` with a point or an exponent, a bool and a `std::string` with no escape and no
/// control character go into `value` with no memory between them. Every other item, and a key that is no
/// plain text, is first a CBOR data item in memory of the heap. It throws `std::bad_alloc` where there is no
/// more memory: the program catches it, or the process ends.
template <path_expression path, detail::stands_for_a_data_item T, detail::edn::text_of_the_notation R,
          detail::index_argument... Indices>
    requires detail::names_one_item_with<path, Indices...> && (!detail::holds_a_view<T>)
const decode_result at_path(const R &text, T &value, const Indices... indices)
{
    return detail::edn::read_the_item_at_the_path(detail::edn::characters_of(text), value, path.view(),
                                                  path.steps(), detail::path_arguments_of(indices...));
}

/// The same read for a `path` that the program knows at run time only: `cbor::edn::at_path(text, value,
/// path)`. `path` holds name and index selectors, and no pair of braces. A text that is no such path is
/// `errc::not_valid_path`, and a path of more than 32 segments is `errc::nested_too_deep`; the offset is then
/// a place in `path`, and no character of `text` was read.
template <detail::stands_for_a_data_item T, detail::edn::text_of_the_notation R>
    requires(!detail::holds_a_view<T>)
const decode_result at_path(const R &text, T &value, std::string_view path)
{
    return detail::edn::parse_the_path_and_read_the_item(detail::edn::characters_of(text), value, path);
}

} // namespace edn

} // namespace cbor

#endif
