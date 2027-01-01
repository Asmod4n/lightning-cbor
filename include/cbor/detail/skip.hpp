// The skip of data items that nothing reads, and the report of an error with its place (RFC 8949, appendix
// C). https://www.rfc-editor.org/rfc/rfc8949#appendix-C
#ifndef CBOR_DETAIL_SKIP_HPP
#define CBOR_DETAIL_SKIP_HPP

#include "head.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <utility>

namespace cbor::detail
{

struct no_report {
    static constexpr bool is_wanted = false;
    constexpr void operator()(errc, std::size_t) const noexcept {}
};

struct report_of_the_error {
    static constexpr bool is_wanted = true;
    decode_result found{0, errc{}};
    constexpr void operator()(errc ec, std::size_t offset) noexcept { found = {offset, ec}; }
};

template <class Report>
constexpr bool the_key_is_new_or_report(bool is_new, std::size_t place_of_the_key, Report &report) noexcept
{
    if (!is_new) [[unlikely]]
        report(errc::duplicate_key, place_of_the_key);
    return is_new;
}

template <byte B, class Report>
constexpr front_and_rest<B> split_at_or_report_the_end(cursor<B> at, std::uint64_t count,
                                                       std::span<const B> encoded, Report &report) noexcept
{
    front_and_rest<B> parts = split_at(std::move(at), count);
    if (!parts.rest()) [[unlikely]]
        report(errc::unexpected_end, encoded.size());
    return parts;
}

template <byte B, class Report>
constexpr front_and_rest<B>
split_at_the_items_or_report_the_end(cursor<B> at, std::uint64_t count, std::uint64_t size_of_one,
                                     std::span<const B> encoded, Report &report) noexcept
{
    return split_at_or_report_the_end(std::move(at), saturating_mul(count, size_of_one), encoded, report);
}

template <byte B, class Report>
constexpr cursor<B> read_head_or_report(cursor<B> at, head &found, std::span<const B> encoded,
                                        Report &report) noexcept
{
    if constexpr (Report::is_wanted) {
        const std::size_t place = place_in(encoded, at);
        cursor<B> next = read_head(std::move(at), found);
        if (!next) {
            const decode_result of_the_head = find_the_error_of_the_head(encoded.subspan(place));
            report(of_the_head.ec, of_the_head.offset + place);
        }
        return next;
    } else {
        return read_head(std::move(at), found);
    }
}

template <byte B, class Report>
constexpr cursor<B> read_the_head_of_an_array_of_or_report(cursor<B> at, std::uint64_t count_of_elements,
                                                           std::span<const B> encoded,
                                                           Report &report) noexcept
{
    const std::size_t place_of_the_array = place_in(encoded, at);
    head found{};
    const cursor<B> next = read_head_or_report(std::move(at), found, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if (found.major != major_type::array || found.argument != count_of_elements) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_array);
        return {};
    }
    return next;
}

template <byte B, class Report>
constexpr cursor<B> read_the_head_of_a_map_or_report(cursor<B> at, typename cursor<B>::count_of_items &pairs,
                                                     std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t place_of_the_map = place_in(encoded, at);
    head found{};
    const cursor<B> next = read_head_or_report(std::move(at), found, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if (found.major != major_type::map) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    pairs.left = found.argument;
    return next;
}

template <byte B> class CBOR_VIEW key_of_a_member
{
    front_and_rest<B> name{};
    bool has_a_name = false;

  public:
    constexpr key_of_a_member() noexcept = default;
    constexpr key_of_a_member(front_and_rest<B> key, bool is_text) noexcept : name{key}, has_a_name{is_text}
    {
    }
    constexpr std::span<const B> front() const noexcept { return name.front(); }
    constexpr cursor<B> rest() const noexcept { return name.rest(); }
    constexpr bool is_a_text() const noexcept { return has_a_name; }
};

template <byte B, class Report>
CBOR_ALWAYS_INLINE constexpr key_of_a_member<B>
read_the_key_of_a_member_or_report(cursor<B> at, std::span<const B> encoded, Report &report) noexcept
{
    head found{};
    cursor<B> next = read_head_or_report(std::move(at), found, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if (found.major != major_type::text_string)
        return {front_and_rest<B>{{}, next}, false};
    return {split_at_or_report_the_end(std::move(next), found.argument, encoded, report), true};
}

template <byte B, class Report>
CBOR_COLD CBOR_NOINLINE constexpr cursor<B>
report_a_reserved_two_byte_encoding_of_a_simple_value(std::size_t place_of_the_head, Report &report) noexcept
{
    report(errc::not_well_formed, place_of_the_head);
    return {};
}

template <byte B, class Report>
constexpr cursor<B> skip_data_items(cursor<B> at, std::uint64_t pending, std::span<const B> encoded,
                                    Report &report) noexcept
{
    while (pending != 0) {
        head found{};
        const std::size_t place_of_the_head = place_in(encoded, at);
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
        --pending;
        if (found.major == major_type::byte_string || found.major == major_type::text_string) {
            at = split_at(std::move(at), found.argument).rest();
        } else if (found.major == major_type::array || found.major == major_type::map) {
            const std::uint64_t items_of_one = found.major == major_type::map ? 2 : 1;
            if (the_count_is_more_than_the_bytes_hold(found.argument, rfc8949::size_of_initial_byte,
                                                      at.remaining())) [[unlikely]] {
                if constexpr (!Report::is_wanted)
                    return {};
                pending = at.remaining() + 1;
            } else {
                pending += found.argument * items_of_one;
            }
        } else if (found.major == major_type::tag) {
            ++pending;
        } else if (is_a_reserved_two_byte_encoding_of_a_simple_value(found)) [[unlikely]] {
            return report_a_reserved_two_byte_encoding_of_a_simple_value<B>(place_of_the_head, report);
        }
        if (!at) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        if (the_count_is_more_than_the_bytes_hold(pending, rfc8949::size_of_initial_byte, at.remaining()))
            [[unlikely]] {
            if constexpr (!Report::is_wanted)
                return {};
            pending = at.remaining() + 1;
        }
    }
    return at;
}

} // namespace cbor::detail

#endif
