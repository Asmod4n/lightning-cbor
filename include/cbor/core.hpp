// The cursor over encoded bytes, and the read and the write of each data item (RFC 8949, sections 3, 3.1
// and 3.3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_CORE_HPP
#define CBOR_CORE_HPP

#include "error.hpp"
#include "rfc8949.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#if defined(__clang__) && defined(__has_cpp_attribute) && __has_cpp_attribute(clang::lifetime_capture_by)
#define CBOR_CAPTURED_BY(value) [[clang::lifetime_capture_by(value)]]
#else
#define CBOR_CAPTURED_BY(value)
#endif

namespace cbor
{

template <class B>
concept byte = std::same_as<B, std::byte> || std::same_as<B, unsigned char> || std::same_as<B, char>;

template <class R>
concept range_of_bytes = std::ranges::contiguous_range<R> && byte<std::ranges::range_value_t<R>>;

namespace detail
{

using rfc8949::major_type;

template <class T>
concept unsigned_integer =
    std::unsigned_integral<T> && !std::same_as<T, bool> && !std::same_as<T, char> &&
    !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> &&
    !std::same_as<T, char32_t>;

template <class T> inline constexpr bool is_a_copied_text_string = false;
template <class Traits, class A>
inline constexpr bool is_a_copied_text_string<std::basic_string<char, Traits, A>> = true;

template <class T> inline constexpr bool is_a_copied_byte_string = false;
template <class A> inline constexpr bool is_a_copied_byte_string<std::vector<std::byte, A>> = true;

template <class T>
concept text_string = is_a_copied_text_string<T> || std::same_as<T, std::string_view>;

template <class T>
concept byte_string = is_a_copied_byte_string<T> || std::same_as<T, std::span<const std::byte>>;

template <class T>
concept string = text_string<T> || byte_string<T>;

template <class T>
concept signed_integer = std::signed_integral<T> && !std::same_as<T, char> && !std::same_as<T, wchar_t>;

template <class T>
concept boolean = std::same_as<T, bool>;

template <class T>
concept null = std::same_as<T, std::nullptr_t>;

template <class T>
concept floating_point = std::same_as<T, float> || std::same_as<T, double>;

template <class T>
concept scalar = unsigned_integer<T> || signed_integer<T> || boolean<T> || null<T> || floating_point<T>;

template <class T> inline constexpr bool is_a_vector = false;
template <class E, class A> inline constexpr bool is_a_vector<std::vector<E, A>> = true;

template <class T>
concept array = is_a_vector<T> && !std::is_arithmetic_v<std::ranges::range_value_t<T>> &&
                !std::same_as<std::ranges::range_value_t<T>, std::byte>;

template <class T> inline constexpr bool is_a_map = false;
template <class K, class V, class C, class A> inline constexpr bool is_a_map<std::map<K, V, C, A>> = true;

template <class T>
concept map = is_a_map<T>;

template <class... Ts> constexpr std::variant<Ts...> &as_variant(std::variant<Ts...> &value) noexcept
{
    return value;
}
template <class... Ts> constexpr const std::variant<Ts...> &as_variant(const std::variant<Ts...> &value) noexcept
{
    return value;
}

template <class T>
concept variant = requires(T &value) { as_variant(value); };

template <variant T> using variant_of = std::remove_reference_t<decltype(as_variant(std::declval<T &>()))>;

template <class T>
concept container = array<T> || map<T> || variant<T>;

template <class T>
concept data_item = scalar<T> || string<T> || container<T>;

inline constexpr std::size_t greatest_nesting_depth = 1024;

template <class T, class... Seen> struct views_in : std::bool_constant<std::ranges::view<T>> {
};
template <class V, class... Seen> struct views_in_an_alternative;
template <class... Ts, class... Seen>
struct views_in_an_alternative<std::variant<Ts...>, Seen...> : std::bool_constant<(views_in<Ts, Seen...>::value || ...)> {
};
template <class T, class... Seen>
    requires(std::same_as<T, Seen> || ...)
struct views_in<T, Seen...> : std::false_type {
};
template <array T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct views_in<T, Seen...> : views_in<std::ranges::range_value_t<T>, T, Seen...> {
};
template <map T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct views_in<T, Seen...>
    : std::bool_constant<views_in<typename T::key_type, T, Seen...>::value ||
                         views_in<typename T::mapped_type, T, Seen...>::value> {
};
template <variant T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct views_in<T, Seen...> : views_in_an_alternative<variant_of<T>, T, Seen...> {
};

template <class T> inline constexpr bool holds_a_view = views_in<T>::value;

template <string T>
inline constexpr major_type major_type_of = text_string<T> ? major_type::text_string : major_type::byte_string;

struct head {
    major_type major;
    std::uint8_t information;
    std::uint64_t argument;
};

template <unsigned_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer;
}
template <signed_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer;
}
template <string T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type_of<T>;
}
template <boolean T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           (found.information == rfc8949::information_of_false || found.information == rfc8949::information_of_true);
}
template <null T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float && found.information == rfc8949::information_of_null;
}
template <floating_point T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information >= rfc8949::information_of_half_precision &&
           found.information <= rfc8949::information_of_double_precision;
}
template <array T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array;
}
template <map T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::map;
}

struct binary_format {
    unsigned bits_of_exponent;
    unsigned bits_of_significand;
    constexpr std::uint64_t greatest_exponent() const noexcept { return (std::uint64_t{1} << bits_of_exponent) - 1; }
    constexpr std::uint64_t mask_of_significand() const noexcept
    {
        return (std::uint64_t{1} << bits_of_significand) - 1;
    }
    constexpr std::uint64_t bias() const noexcept { return greatest_exponent() >> 1; }
};
inline constexpr binary_format binary16{5, 10};
inline constexpr binary_format binary32{8, 23};
inline constexpr binary_format binary64{11, 52};

constexpr std::uint64_t bits_in_a_wider_format(std::uint64_t bits, binary_format from, binary_format to) noexcept
{
    const std::uint64_t sign = bits >> (from.bits_of_exponent + from.bits_of_significand);
    const std::uint64_t exponent = (bits >> from.bits_of_significand) & from.greatest_exponent();
    const std::uint64_t significand = bits & from.mask_of_significand();
    const unsigned more_bits_of_significand = to.bits_of_significand - from.bits_of_significand;
    const std::uint64_t wider_sign = sign << (to.bits_of_exponent + to.bits_of_significand);
    if (exponent == from.greatest_exponent())
        return wider_sign | (to.greatest_exponent() << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (exponent != 0)
        return wider_sign | ((exponent - from.bias() + to.bias()) << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (significand == 0)
        return wider_sign;
    const auto bits_of_uint64 = static_cast<unsigned>(std::numeric_limits<std::uint64_t>::digits);
    const auto leading_zeros = static_cast<unsigned>(std::countl_zero(significand)) -
                               (bits_of_uint64 - from.bits_of_significand);
    const std::uint64_t normalized = (significand << (leading_zeros + 1)) & from.mask_of_significand();
    return wider_sign | ((to.bias() - from.bias() - leading_zeros) << to.bits_of_significand) |
           (normalized << more_bits_of_significand);
}

template <byte B> constexpr std::uint8_t to_uint8(B from) noexcept
{
    return static_cast<std::uint8_t>(from);
}

template <byte To, byte From> constexpr std::span<const To> view_as(std::span<const From> bytes) noexcept
{
    if constexpr (std::same_as<To, From>)
        return bytes;
    else
        return std::span<const To>{reinterpret_cast<const To *>(bytes.data()), bytes.size()};
}

template <byte B> class cursor;

template <byte B> struct front_and_rest {
    std::span<const B> front;
    cursor<B> rest;
};

template <byte B> class cursor
{
    std::span<const B> bytes;
    constexpr explicit cursor(std::span<const B> rest) noexcept : bytes{rest} {}
    template <byte C> friend constexpr cursor<C> start_at(std::span<const C> encoded) noexcept;
    template <byte C> friend constexpr front_and_rest<C> split_at(cursor<C> at, std::uint64_t count) noexcept;
    template <byte C> friend constexpr cursor<C> peek(const cursor<C> &at) noexcept;

  public:
    constexpr cursor() noexcept = default;
    cursor(const cursor &) = delete;
    cursor &operator=(const cursor &) = delete;
    constexpr cursor(cursor &&) noexcept = default;
    constexpr cursor &operator=(cursor &&) noexcept = default;
    constexpr explicit operator bool() const noexcept { return bytes.data() != nullptr; }
    constexpr std::size_t remaining() const noexcept { return bytes.size(); }
};

template <byte B> constexpr cursor<B> start_at(std::span<const B> encoded) noexcept
{
    return cursor<B>{encoded};
}

template <byte B> constexpr cursor<B> peek(const cursor<B> &at) noexcept
{
    return cursor<B>{at.bytes};
}

template <byte B> constexpr front_and_rest<B> split_at(cursor<B> at, std::uint64_t count) noexcept
{
    if (count > at.bytes.size() || !at) [[unlikely]]
        return {};
    const auto checked_count = static_cast<std::size_t>(count);
    return {at.bytes.first(checked_count), cursor<B>{at.bytes.subspan(checked_count)}};
}

constexpr std::size_t count_of_following_bytes(std::uint8_t additional_information) noexcept
{
    return std::size_t{1} << (additional_information - rfc8949::least_information_with_following_bytes);
}

template <byte B> constexpr cursor<B> read_head(cursor<B> at, head &found) noexcept
{
    front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest) [[unlikely]]
        return {};
    const std::uint8_t initial_byte = to_uint8(initial.front.front());
    found.major = major_type{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    found.information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    if (found.information < rfc8949::least_information_with_following_bytes) {
        found.argument = found.information;
        return std::move(initial.rest);
    }
    if (found.information > rfc8949::greatest_information_with_following_bytes) [[unlikely]]
        return {};
    front_and_rest<B> following = split_at(std::move(initial.rest), count_of_following_bytes(found.information));
    if (!following.rest) [[unlikely]]
        return {};
    std::uint64_t in_network_byte_order = 0;
    for (const B next : following.front)
        in_network_byte_order = (in_network_byte_order << rfc8949::bits_of_a_byte) | to_uint8(next);
    found.argument = in_network_byte_order;
    return std::move(following.rest);
}

template <byte B, unsigned_integer T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return {};
    value = static_cast<T>(found.argument);
    return next;
}

template <byte B, signed_integer T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return {};
    value = found.major == major_type::negative_integer ? static_cast<T>(static_cast<std::int64_t>(~found.argument))
                                                        : static_cast<T>(found.argument);
    return next;
}

template <byte B, boolean T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = found.information == rfc8949::information_of_true;
    return next;
}

template <byte B, null T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = nullptr;
    return next;
}

constexpr std::uint64_t bits_of_double_precision(const head &found) noexcept
{
    if (found.information == rfc8949::information_of_half_precision)
        return bits_in_a_wider_format(found.argument, binary16, binary64);
    if (found.information == rfc8949::information_of_single_precision)
        return bits_in_a_wider_format(found.argument, binary32, binary64);
    return found.argument;
}

constexpr bool is_a_nan(double value) noexcept
{
    return value != value;
}

constexpr bool narrow_with_no_loss(double wide, float &narrow) noexcept
{
    if (is_a_nan(wide)) {
        const std::uint64_t bits = std::bit_cast<std::uint64_t>(wide);
        const unsigned lost_bits = binary64.bits_of_significand - binary32.bits_of_significand;
        const std::uint64_t payload = bits & binary64.mask_of_significand();
        if ((payload & ((std::uint64_t{1} << lost_bits) - 1)) != 0)
            return false;
        const std::uint64_t sign = bits >> (binary64.bits_of_exponent + binary64.bits_of_significand);
        narrow = std::bit_cast<float>(static_cast<std::uint32_t>(
            (sign << (binary32.bits_of_exponent + binary32.bits_of_significand)) |
            (binary32.greatest_exponent() << binary32.bits_of_significand) | (payload >> lost_bits)));
        return true;
    }
    const bool is_infinite = wide == std::numeric_limits<double>::infinity() ||
                             wide == -std::numeric_limits<double>::infinity();
    const double greatest = std::numeric_limits<float>::max();
    if (!is_infinite && (wide > greatest || wide < -greatest))
        return false;
    narrow = static_cast<float>(wide);
    return static_cast<double>(narrow) == wide;
}

template <byte B, floating_point T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    const double wide = std::bit_cast<double>(bits_of_double_precision(found));
    if constexpr (std::same_as<T, double>) {
        value = wide;
    } else {
        if (!narrow_with_no_loss(wide, value)) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, string T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    using element = std::ranges::range_value_t<T>;
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found)) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest) [[unlikely]]
        return {};
    if constexpr (holds_a_view<T>) {
        value = T{view_as<element>(content.front)};
    } else if constexpr (std::same_as<element, B>) {
        value.assign(content.front.begin(), content.front.end());
    } else {
        if consteval {
            value.assign_range(content.front |
                               std::views::transform([](B from) { return static_cast<element>(from); }));
        } else {
            const std::span<const element> same_bytes = view_as<element>(content.front);
            value.assign(same_bytes.begin(), same_bytes.end());
        }
    }
    return std::move(content.rest);
}

template <class T> constexpr bool fits(const head &found) noexcept
{
    if constexpr (unsigned_integer<T> || signed_integer<T>) {
        return std::in_range<T>(found.argument);
    } else if constexpr (std::same_as<T, float>) {
        float narrow = 0;
        return narrow_with_no_loss(std::bit_cast<double>(bits_of_double_precision(found)), narrow);
    } else {
        return true;
    }
}

template <class... Ts> constexpr bool an_alternative_takes(const std::variant<Ts...> *, const head &found) noexcept
{
    return ((takes<Ts>(found) && fits<Ts>(found)) || ...);
}

template <variant T> constexpr bool takes(const head &found) noexcept
{
    return an_alternative_takes(static_cast<variant_of<T> *>(nullptr), found);
}

template <byte B, class T> constexpr cursor<B> read_nested(cursor<B> at, T &value, std::size_t levels_left)
{
    if constexpr (container<T>) {
        if (levels_left == 0) [[unlikely]]
            return {};
        return read(std::move(at), value, levels_left - 1);
    } else {
        return read(std::move(at), value);
    }
}

template <byte B, array T> constexpr cursor<B> read(cursor<B> at, T &value, std::size_t levels_left)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value.clear();
    value.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(found.argument, next.remaining())));
    for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
        next = read_nested(std::move(next), value.emplace_back(), levels_left);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, map T> constexpr cursor<B> read(cursor<B> at, T &value, std::size_t levels_left)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
        typename T::key_type key{};
        next = read_nested(std::move(next), key, levels_left);
        if (!next) [[unlikely]]
            return {};
        const auto [place, inserted] = value.try_emplace(std::move(key));
        if (!inserted) [[unlikely]]
            return {};
        next = read_nested(std::move(next), place->second, levels_left);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <std::size_t I, byte B, class... Ts>
constexpr cursor<B> read_the_alternative_that_takes(cursor<B> at, std::variant<Ts...> &value, const head &found,
                                                    std::size_t levels_left)
{
    if constexpr (I == sizeof...(Ts)) {
        return {};
    } else {
        using alternative = std::variant_alternative_t<I, std::variant<Ts...>>;
        if (takes<alternative>(found) && fits<alternative>(found))
            return read_nested(std::move(at), value.template emplace<I>(), levels_left);
        return read_the_alternative_that_takes<I + 1>(std::move(at), value, found, levels_left);
    }
}

template <byte B, variant T> constexpr cursor<B> read(cursor<B> at, T &value, std::size_t levels_left)
{
    head found{};
    if (!read_head(peek(at), found)) [[unlikely]]
        return {};
    return read_the_alternative_that_takes<0>(std::move(at), as_variant(value), found, levels_left);
}

template <data_item T, byte B>
constexpr decode_result find_the_error(std::span<const B> encoded, std::size_t levels_left);

template <data_item T, byte B>
constexpr decode_result find_the_error_inside(std::span<const B> encoded, std::size_t place, std::size_t levels_left)
{
    if constexpr (container<T>) {
        if (levels_left == 0)
            return {place, errc::nesting_too_deep};
        --levels_left;
    }
    decode_result inside = find_the_error<T>(encoded.subspan(place), levels_left);
    inside.offset += place;
    return inside;
}

template <std::size_t I, byte B, class... Ts>
constexpr decode_result find_the_error_in_the_alternative_that_takes(const std::variant<Ts...> *value,
                                                                     std::span<const B> encoded, const head &found,
                                                                     std::size_t levels_left)
{
    if constexpr (I == sizeof...(Ts)) {
        return {0, errc::incorrect_type};
    } else {
        using alternative = std::variant_alternative_t<I, std::variant<Ts...>>;
        if (takes<alternative>(found) && fits<alternative>(found))
            return find_the_error_inside<alternative>(encoded, 0, levels_left);
        return find_the_error_in_the_alternative_that_takes<I + 1>(value, encoded, found, levels_left);
    }
}

template <data_item T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error(std::span<const B> encoded, std::size_t levels_left)
{
    if (encoded.empty())
        return {encoded.size(), errc::unexpected_end};
    const std::size_t place_of_the_head = 0;
    const std::uint8_t initial_byte = to_uint8(encoded.front());
    const major_type major{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    const auto information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    const bool has_a_length = major == major_type::byte_string || major == major_type::text_string ||
                              major == major_type::array || major == major_type::map;
    if (information == rfc8949::information_of_indefinite_length && has_a_length)
        return {place_of_the_head, errc::indefinite_length};
    if (information > rfc8949::greatest_information_with_following_bytes)
        return {place_of_the_head, errc::not_well_formed};
    head found{};
    cursor<B> next = read_head(start_at(encoded), found);
    if (!next)
        return {encoded.size(), errc::unexpected_end};
    if (!takes<T>(found))
        return {place_of_the_head, errc::incorrect_type};
    if constexpr (array<T>) {
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            std::ranges::range_value_t<T> probe{};
            const std::size_t place = encoded.size() - next.remaining();
            next = read_nested(std::move(next), probe, levels_left);
            if (!next)
                return find_the_error_inside<std::ranges::range_value_t<T>>(encoded, place, levels_left);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (map<T>) {
        T probe{};
        for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
            typename T::key_type key{};
            const std::size_t place_of_the_key = encoded.size() - next.remaining();
            next = read_nested(std::move(next), key, levels_left);
            if (!next)
                return find_the_error_inside<typename T::key_type>(encoded, place_of_the_key, levels_left);
            const auto [place, inserted] = probe.try_emplace(std::move(key));
            if (!inserted)
                return {place_of_the_key, errc::duplicate_key};
            const std::size_t place_of_the_value = encoded.size() - next.remaining();
            next = read_nested(std::move(next), place->second, levels_left);
            if (!next)
                return find_the_error_inside<typename T::mapped_type>(encoded, place_of_the_value, levels_left);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (variant<T>) {
        return find_the_error_in_the_alternative_that_takes<0>(static_cast<variant_of<T> *>(nullptr), encoded,
                                                               found, levels_left);
    } else if constexpr (string<T>) {
        return {encoded.size(), errc::unexpected_end};
    } else {
        return {place_of_the_head, errc::value_out_of_range};
    }
}

template <unsigned_integer T>
constexpr std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)>
head_in_native_width(major_type major, T argument) noexcept
{
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> head{};
    const auto information = static_cast<unsigned>(rfc8949::least_information_with_following_bytes) +
                             static_cast<unsigned>(std::countr_zero(sizeof(T)));
    head.front() = static_cast<std::byte>(
        (static_cast<unsigned>(std::to_underlying(major)) << rfc8949::bits_of_additional_information) | information);
    std::uint64_t rest = argument;
    for (std::byte &place : head | std::views::drop(rfc8949::size_of_initial_byte) | std::views::reverse) {
        place = static_cast<std::byte>(rest & rfc8949::mask_of_a_byte);
        rest >>= rfc8949::bits_of_a_byte;
    }
    return head;
}

struct shortest_head {
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(std::uint64_t)> bytes;
    std::size_t size;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{bytes}.first(size); }
};

constexpr shortest_head head_in_shortest_form(major_type major, std::uint64_t argument) noexcept
{
    const unsigned shifted_major = static_cast<unsigned>(std::to_underlying(major))
                                   << rfc8949::bits_of_additional_information;
    shortest_head head{};
    if (argument < rfc8949::least_information_with_following_bytes) {
        head.bytes.front() = static_cast<std::byte>(shifted_major | argument);
        head.size = rfc8949::size_of_initial_byte;
        return head;
    }
    const auto place = [&](const auto &wide) {
        std::ranges::copy(wide, head.bytes.begin());
        head.bytes.front() = static_cast<std::byte>(shifted_major | (std::to_integer<unsigned>(wide.front()) &
                                                                     rfc8949::mask_of_additional_information));
        head.size = wide.size();
    };
    if (std::in_range<std::uint8_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint8_t>(argument)));
    else if (std::in_range<std::uint16_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint16_t>(argument)));
    else if (std::in_range<std::uint32_t>(argument))
        place(head_in_native_width(major, static_cast<std::uint32_t>(argument)));
    else
        place(head_in_native_width(major, argument));
    return head;
}

template <unsigned_integer T> constexpr auto data_item_of(T value) noexcept
{
    return head_in_native_width(major_type::unsigned_integer, value);
}

template <signed_integer T> constexpr auto data_item_of(T value) noexcept
{
    using argument = std::make_unsigned_t<T>;
    return value < 0 ? head_in_native_width(major_type::negative_integer, static_cast<argument>(~value))
                     : head_in_native_width(major_type::unsigned_integer, static_cast<argument>(value));
}

constexpr std::array<std::byte, rfc8949::size_of_initial_byte> simple_value(std::uint8_t information) noexcept
{
    return {static_cast<std::byte>((static_cast<unsigned>(std::to_underlying(major_type::simple_or_float))
                                    << rfc8949::bits_of_additional_information) |
                                   information)};
}

template <boolean T> constexpr auto data_item_of(T value) noexcept
{
    return simple_value(value ? rfc8949::information_of_true : rfc8949::information_of_false);
}

template <null T> constexpr auto data_item_of(T) noexcept
{
    return simple_value(rfc8949::information_of_null);
}

constexpr auto data_item_of(float value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint32_t>(value));
}

constexpr auto data_item_of(double value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint64_t>(value));
}

template <byte B, class A> struct growing_sink {
    std::vector<B, A> &destination;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes)
    {
        destination.append_range(bytes | std::views::transform([](auto from) { return static_cast<B>(from); }));
    }
};

template <byte B> struct fixed_sink {
    std::span<B> destination;
    std::size_t size = 0;
    bool is_too_small = false;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes) noexcept
    {
        if (is_too_small || destination.size() - size < std::ranges::size(bytes)) [[unlikely]] {
            is_too_small = true;
            return;
        }
        std::ranges::transform(bytes, destination.subspan(size).begin(),
                               [](auto from) { return static_cast<B>(from); });
        size += std::ranges::size(bytes);
    }
};

template <class S, scalar T> constexpr void append(S &sink, const T &value)
{
    sink.put(data_item_of(value));
}

template <class S, string T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type_of<T>, value.size()).used());
    sink.put(value);
}

template <class S, array T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::array, value.size()).used());
    for (const auto &element : value)
        append(sink, element);
}

template <class S, map T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::map, value.size()).used());
    for (const auto &[key, mapped] : value) {
        append(sink, key);
        append(sink, mapped);
    }
}

template <class S, variant T> constexpr void append(S &sink, const T &value)
{
    std::visit([&sink](const auto &alternative) { append(sink, alternative); }, as_variant(value));
}

template <range_of_bytes R> constexpr std::span<const std::ranges::range_value_t<R>> bytes_of(const R &encoded) noexcept
{
    return std::span<const std::ranges::range_value_t<R>>{std::ranges::data(encoded), std::ranges::size(encoded)};
}

}
}

#endif
