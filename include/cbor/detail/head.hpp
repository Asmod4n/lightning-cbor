// The head of a data item and the cursor over encoded bytes (RFC 8949, section 3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_DETAIL_HEAD_HPP
#define CBOR_DETAIL_HEAD_HPP

#include "../error.hpp"
#include "../types.hpp"
#include "bytes.hpp"
#include "checks.hpp"
#include "concepts.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

template <string T>
inline constexpr major_type major_type_of =
    text_string<T> ? major_type::text_string : major_type::byte_string;

struct head {
    major_type major;
    std::uint8_t information;
    std::uint64_t argument;
};

constexpr void read_the_initial_byte(std::uint8_t initial_byte, head &found) noexcept
{
    found.major =
        major_type{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    found.information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    found.argument = found.information;
}

constexpr std::uint8_t initial_byte_of(major_type major, unsigned information) noexcept
{
    return static_cast<std::uint8_t>(
        (unsigned{std::to_underlying(major)} << rfc8949::bits_of_additional_information) | information);
}

template <unsigned_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer;
}
inline constexpr std::uint64_t tag_of_an_unsigned_bignum = 2;
inline constexpr std::uint64_t tag_of_a_negative_bignum = 3;

constexpr bool is_the_tag_of_a_bignum(const head &found) noexcept
{
    return found.major == major_type::tag &&
           (found.argument == tag_of_an_unsigned_bignum || found.argument == tag_of_a_negative_bignum);
}

#if defined(__SIZEOF_INT128__)
template <class T>
    requires is_the_bignum<T> || big_integer_of_a_library<T>
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer ||
           is_the_tag_of_a_bignum(found);
}

template <integer_of_128_bits T> constexpr bool takes(const head &found) noexcept
{
    const bool holds_a_negative_value = std::same_as<T, signed_integer_of_128_bits>;
    if (found.major == major_type::unsigned_integer)
        return true;
    if (found.major == major_type::negative_integer)
        return holds_a_negative_value;
    return found.major == major_type::tag &&
           (found.argument == tag_of_an_unsigned_bignum ||
            (holds_a_negative_value && found.argument == tag_of_a_negative_bignum));
}
#endif
template <signed_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer;
}
template <string T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type_of<T>;
}
template <character T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::text_string;
}
template <boolean T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           (found.information == rfc8949::information_of_false ||
            found.information == rfc8949::information_of_true);
}
template <null T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float && found.information == rfc8949::information_of_null;
}
template <undefined T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information == rfc8949::information_of_undefined;
}
template <simple T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           (found.information < rfc8949::information_of_false ||
            (found.information == rfc8949::information_of_a_simple_value_in_a_following_byte &&
             found.argument >= rfc8949::least_simple_value_in_a_following_byte));
}
template <class T>
    requires is_the_data_item<T>
constexpr bool takes(const head &) noexcept
{
    return true;
}
template <type_with_tags_of_its_own T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::tag && std::ranges::contains(tags_of_its_own<T>, found.argument);
}
constexpr bool is_an_integer(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer;
}
constexpr bool is_a_floating_point_number(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information >= rfc8949::information_of_half_precision &&
           found.information <= rfc8949::information_of_double_precision;
}
template <floating_point T> constexpr bool takes(const head &found) noexcept
{
    return is_a_floating_point_number(found) || is_an_integer(found);
}
template <array_of_any_count T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array;
}
template <class T>
    requires std_array<T> || tuple_of_items<T>
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array && found.argument == std::tuple_size_v<T>;
}
template <byte_string_of_fixed_size T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::byte_string && found.argument == std::tuple_size_v<T>;
}
template <optional_item T> constexpr bool takes(const head &found) noexcept
{
    return takes<std::nullptr_t>(found) || takes<typename T::value_type>(found);
}
template <set T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array ||
           (found.major == major_type::tag && found.argument == tag_of_a_set);
}
template <typed_array_that_is_read T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array || found.major == major_type::tag;
}
template <class T>
    requires map<T> || (structure<T> && !lists_its_elements<T>)
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::map;
}
template <class T>
    requires structure<T> && lists_its_elements<T>
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array &&
           found.argument ==
               std::tuple_size_v<std::remove_cvref_t<decltype(cbor::describe_members<T>::elements)>>;
}

template <byte B> class front_and_rest;

template <byte B> class [[nodiscard]] CBOR_VIEW cursor
{
    std::span<const B> bytes{};
    constexpr explicit cursor(std::span<const B> rest) noexcept : bytes{rest} {}
    constexpr bool is_after_an_error() const noexcept
    {
#if defined(__clang__)
        return bytes.empty() && bytes.data() == nullptr;
#else
        return bytes.data() == nullptr;
#endif
    }
    template <byte C> friend constexpr cursor<C> start_at(std::span<const C> encoded) noexcept;
    template <byte C> friend constexpr front_and_rest<C> split_at(cursor<C> at, std::uint64_t count) noexcept;

  public:
    using whole = std::span<const B>;
    struct count_of_items {
        std::uint64_t left = 0;
    };
    constexpr cursor() noexcept = default;
    constexpr explicit operator bool() const noexcept { return bytes.data() != nullptr; }
    constexpr std::size_t remaining() const noexcept { return bytes.size(); }
    constexpr std::span<const B> remaining_bytes() const noexcept { return bytes; }
    constexpr bool starts_with(std::uint8_t first) const noexcept
    {
        return !bytes.empty() && to_uint8(bytes.front()) == first;
    }
    constexpr bool reads_the_next_head(head &found) const noexcept
    {
        return bool{read_head(cursor{bytes}, found)};
    }
};

template <byte B> class CBOR_VIEW front_and_rest
{
    std::span<const B> first_bytes{};
    cursor<B> next{};

  public:
    constexpr front_and_rest() noexcept = default;
    constexpr front_and_rest(std::span<const B> first, cursor<B> after) noexcept
        : first_bytes{first}, next{after}
    {
    }
    constexpr std::span<const B> front() const noexcept { return first_bytes; }
    constexpr cursor<B> rest() const noexcept { return next; }
};

template <byte B> constexpr cursor<B> start_at(std::span<const B> encoded) noexcept
{
    return cursor<B>{encoded};
}

template <byte B>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B> split_at(cursor<B> at, std::uint64_t count) noexcept
{
    if (count > at.bytes.size() || at.is_after_an_error()) [[unlikely]]
        return {};
    const auto checked_count = static_cast<std::size_t>(count);
    return {at.bytes.first(checked_count), cursor<B>{at.bytes.subspan(checked_count)}};
}

template <byte B> constexpr std::size_t place_in(std::span<const B> encoded, cursor<B> at) noexcept
{
    return encoded.size() - at.remaining();
}

constexpr std::size_t count_of_following_bytes(std::uint8_t additional_information) noexcept
{
    return std::size_t{1} << static_cast<unsigned>(additional_information -
                                                   rfc8949::least_information_with_following_bytes);
}

constexpr bool is_a_reserved_two_byte_encoding_of_a_simple_value(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information == rfc8949::information_of_a_simple_value_in_a_following_byte &&
           found.argument < rfc8949::least_simple_value_in_a_following_byte;
}

template <byte B> CBOR_ALWAYS_INLINE constexpr cursor<B> read_head(cursor<B> at, head &found) noexcept
{
    front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest()) [[unlikely]]
        return {};
    read_the_initial_byte(to_uint8(initial.front().front()), found);
    if (found.information < rfc8949::least_information_with_following_bytes)
        return initial.rest();
    if (found.information > rfc8949::greatest_information_with_following_bytes) [[unlikely]]
        return {};
    front_and_rest<B> following = split_at(initial.rest(), count_of_following_bytes(found.information));
    if (!following.rest()) [[unlikely]]
        return {};
    std::uint64_t in_network_byte_order = 0;
    for (const B next : following.front())
        in_network_byte_order = (in_network_byte_order << rfc8949::bits_of_a_byte) | to_uint8(next);
    found.argument = in_network_byte_order;
    return following.rest();
}

inline constexpr std::uint8_t initial_byte_of_null =
    initial_byte_of(major_type::simple_or_float, rfc8949::information_of_null);

template <class S>
concept source_of_items = requires {
    typename S::whole;
    typename S::count_of_items;
};
template <class S> inline constexpr bool knows_the_count_of_items = false;
template <byte B> inline constexpr bool knows_the_count_of_items<cursor<B>> = true;

template <byte B> constexpr bool is_at_null(cursor<B> at) noexcept
{
    return at.starts_with(initial_byte_of_null);
}

template <byte B>
constexpr cursor<B> read_the_head_of_a_container(cursor<B> at, major_type major,
                                                 std::size_t least_size_of_an_item,
                                                 typename cursor<B>::count_of_items &count) noexcept
{
    head found{};
    const cursor<B> next = read_head(std::move(at), found);
    if (!next || found.major != major ||
        the_count_is_more_than_the_bytes_hold(found.argument, least_size_of_an_item, next.remaining()))
        [[unlikely]]
        return {};
    count.left = found.argument;
    return next;
}

template <byte B>
constexpr cursor<B> read_the_head_of_the_array_of_a_set(cursor<B> at, std::size_t least_size_of_an_item,
                                                        typename cursor<B>::count_of_items &count) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (next && found.major == major_type::tag) {
        if (found.argument != tag_of_a_set) [[unlikely]]
            return {};
        next = read_head(std::move(next), found);
    }
    if (!next || found.major != major_type::array ||
        the_count_is_more_than_the_bytes_hold(found.argument, least_size_of_an_item, next.remaining()))
        [[unlikely]]
        return {};
    count.left = found.argument;
    return next;
}

template <byte B>
constexpr cursor<B> read_the_head_of_an_array_of(cursor<B> at, std::uint64_t count_of_elements) noexcept
{
    head found{};
    const cursor<B> next = read_head(std::move(at), found);
    if (!next || found.major != major_type::array || found.argument != count_of_elements) [[unlikely]]
        return {};
    return next;
}

template <byte B>
CBOR_ALWAYS_INLINE constexpr bool goes_to_another_item(cursor<B> &,
                                                       typename cursor<B>::count_of_items &count) noexcept
{
    const bool is_there = count.left != 0;
    count.left -= is_there ? 1 : 0;
    return is_there;
}
template <byte B> constexpr cursor<B> behind_the_separator_before(std::size_t, cursor<B> at) noexcept
{
    return at;
}
template <byte B> constexpr cursor<B> behind_the_end_of_an_array_of(std::size_t, cursor<B> at) noexcept
{
    return at;
}
template <byte B> constexpr cursor<B> behind_the_separator_of_a_key(cursor<B> at) noexcept
{
    return at;
}

template <byte B>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B> read_the_content_of_a_string(cursor<B> at,
                                                                            major_type major) noexcept
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || found.major != major) [[unlikely]]
        return {};
    return split_at(std::move(after_the_head), found.argument);
}

template <byte B> constexpr cursor<B> read_the_tag_number(cursor<B> at, std::uint64_t number) noexcept
{
    head found{};
    at = read_head(std::move(at), found);
    if (found.major != major_type::tag || found.argument != number) [[unlikely]]
        return {};
    return at;
}

template <byte B> constexpr cursor<B> read_the_tag(cursor<B> at, tag_of_the_type tag) noexcept
{
    if (tag.requirement == tag_requirement::tag)
        return read_the_tag_number(std::move(at), tag.number);
    if (tag.requirement == tag_requirement::optional_tag) {
        head found{};
        if (at.reads_the_next_head(found) && found.major == major_type::tag && found.argument == tag.number)
            return read_the_tag_number(std::move(at), tag.number);
    }
    return at;
}

template <byte B>
CBOR_COLD constexpr decode_result find_the_error_of_the_head(std::span<const B> encoded) noexcept
{
    if (encoded.empty())
        return {encoded.size(), errc::unexpected_end};
    const std::size_t place_of_the_head = 0;
    head initial{};
    read_the_initial_byte(to_uint8(encoded.front()), initial);
    const bool has_a_length = initial.major == major_type::byte_string ||
                              initial.major == major_type::text_string ||
                              initial.major == major_type::array || initial.major == major_type::map;
    if (initial.information == rfc8949::information_of_indefinite_length && has_a_length)
        return {place_of_the_head, errc::indefinite_length};
    if (initial.information > rfc8949::greatest_information_with_following_bytes)
        return {place_of_the_head, errc::not_well_formed};
    head found{};
    if (!read_head(start_at(encoded), found))
        return {encoded.size(), errc::unexpected_end};
    if (is_a_reserved_two_byte_encoding_of_a_simple_value(found))
        return {place_of_the_head, errc::not_well_formed};
    return {place_of_the_head, errc{}};
}

template <byte B>
CBOR_COLD constexpr decode_result name_a_shared_value(std::span<const B> encoded,
                                                      decode_result error) noexcept
{
    if (error.ec != errc::incorrect_type)
        return error;
    const cursor<B> at = start_at(encoded.subspan(error.offset));
    if (read_the_tag_number(at, tag_of_a_shareable) || read_the_tag_number(at, tag_of_a_sharedref))
        return {error.offset, errc::shared_value_not_supported};
    return error;
}

} // namespace cbor::detail

#endif
