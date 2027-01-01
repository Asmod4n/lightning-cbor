// cbor::structs::parse_edn and cbor::edn::parse: one item of a text in JSON or in the diagnostic notation of
// CBOR (EDN) becomes a C++ value or a data item of any kind.
// https://datatracker.ietf.org/doc/html/draft-ietf-cbor-edn-literals-29
#ifndef CBOR_PARSE_EDN_HPP
#define CBOR_PARSE_EDN_HPP

#include "edn_path.hpp"
#include "owning.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace cbor
{

namespace detail::edn
{

struct first_item_of_a_text {
    item_at_a_path found;
    std::size_t start_of_the_next = 0;
};
first_item_of_a_text first_item_of(std::string_view text);

struct place_of_an_item {
    std::size_t start;
    std::size_t start_of_the_next;
};
template <byte_of_a_message B>
std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<B> &message,
                                                                  std::string_view text);
extern template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<std::byte> &,
                                                                                  std::string_view);
extern template std::optional<place_of_an_item> append_the_first_item_of_the_text(std::vector<char> &,
                                                                                  std::string_view);

template <byte_of_a_message B>
decode_result replace_by_the_first_item_of(std::vector<B> &message, data_item<B> &item,
                                           std::string_view text);
extern template decode_result replace_by_the_first_item_of(std::vector<std::byte> &, data_item<std::byte> &,
                                                           std::string_view);
extern template decode_result replace_by_the_first_item_of(std::vector<char> &, data_item<char> &,
                                                           std::string_view);

inline constexpr std::size_t size_of_a_usual_item = 1024;

template <stands_for_a_data_item T>
CBOR_COLD decode_result read_the_first_item_over_its_message(std::string_view text, T &value)
{
    std::vector<std::byte> message;
    message.reserve(size_of_a_usual_item);
    if (const std::optional<place_of_an_item> place = append_the_first_item_of_the_text(message, text)) {
        const errc error = structs::decode(message, value).ec;
        return {error == errc{} ? place->start_of_the_next : place->start, error};
    }
    const auto [found, start_of_the_next] = first_item_of(text);
    if (found.result.ec != errc{}) [[unlikely]] {
        empty_and_keep_the_allocator(value);
        return found.result;
    }
    const decode_result read = read_the_found_item(text, std::string_view{}, found, value);
    if (read.ec != errc{}) [[unlikely]]
        return read;
    return {start_of_the_next, errc{}};
}

std::optional<std::size_t> offset_behind_the_separator(std::string_view text, std::string_view rest) noexcept;

template <stands_for_a_data_item T> decode_result read_the_first_item_of(std::string_view text, T &value)
{
    const std::string_view rest = read_the_item_that_starts(text, behind_the_blank_space_of(text), value);
    if (rest.data() != nullptr) [[likely]] {
        if (const std::optional<std::size_t> offset = offset_behind_the_separator(text, rest)) [[likely]]
            return {*offset, errc{}};
    }
    return read_the_first_item_over_its_message(text, value);
}

} // namespace detail::edn

namespace structs
{

/// Reads the first item of a `text` in JSON or in the diagnostic notation of CBOR (EDN) into `value`, a
/// struct, a number, a time, an address, a container or each other type that `cbor::structs::decode` fills:
/// `person p; cbor::structs::parse_edn(text, p);`. `value` is what `cbor::structs::decode` gives for the
/// message that `cbor::parse_edn` makes of the item, and `text` has each type that `cbor::parse_edn` takes. A
/// view in `value` does not compile, because a text with an escape is no part of `text`.
///
/// After a success, the offset is the place where the next call goes on: behind the item, the blank space and
/// one comma. It is the size of `text` where no other item follows, and a fault that stands there is an error
/// of the next call. After an error, `value` holds `T{}`, and the error is one of `cbor::parse_edn` with its
/// place in `text`, or one of `cbor::structs::decode` with the place of the item. A `text` with no item is
/// `errc::unexpected_end`.
///
/// Numbers, strings, arrays, maps and structs go from `text` into `value` with no message between them. A
/// string with an escape, a list in a `std::pmr` container, and a part
/// that JSON does not have, such as a time or an address, is first a CBOR data item in memory of the heap.
/// Where `text` has a fault, or can lie in `value`, that is the whole item. It throws `std::bad_alloc` where
/// there is no more memory; `value` then holds a part of the item, and the program catches the exception, or
/// the process ends.
template <detail::edn::text_of_the_notation R, detail::stands_for_a_data_item T>
    requires(!detail::holds_a_view<T>)
const decode_result parse_edn(const R &text, T &value)
{
    return detail::edn::read_the_first_item_of(detail::edn::characters_of(text), value);
}

} // namespace structs

namespace edn
{

/// Reads the first item of a `text` in JSON or in the diagnostic notation of CBOR (EDN) as a data item of any
/// kind, for a program that does not know what the text holds:
/// `cbor::owning<cbor::data_item<std::byte>> item; cbor::edn::parse(text, item);`. The message in `item` is
/// this one item in CBOR and replaces the message before; its memory is used again. `*item` then goes to
/// `decode`, `at_path`, `diagnose` and `encode`. `text`, the offset and the errors are those of
/// `cbor::structs::parse_edn`; after an error, `item` holds no message and an empty `cbor::data_item`. It
/// throws `std::invalid_argument` where `text` lies in the message of `item`, which then stays as it was. It
/// throws `std::bad_alloc` where there is no more memory, and `item` is then empty as after an error: the
/// program catches it, or the process ends.
template <detail::edn::text_of_the_notation R, detail::edn::byte_of_a_message B>
const decode_result parse(const R &text, owning<data_item<B>, std::vector<B>> &item)
{
    return detail::reader_of_an_owning::change(item, [&text](std::vector<B> &message, data_item<B> &value) {
        return detail::edn::replace_by_the_first_item_of(message, value, detail::edn::characters_of(text));
    });
}

} // namespace edn

} // namespace cbor

#endif
