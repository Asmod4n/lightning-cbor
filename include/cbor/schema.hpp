// cbor::schema: a plain struct of the user becomes CBOR in which every item has one fixed size, so the place of
// each member is known at compile time (RFC 8949, section 3). The bytes are well-formed and valid CBOR; they
// are not deterministically encoded in the sense of section 4.2, because a number keeps the width of its type.
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_SCHEMA_HPP
#define CBOR_SCHEMA_HPP

#include "core.hpp"
#include "members.hpp"
#include "path.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <numeric>
#include <ranges>
#include <span>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cbor
{

namespace detail
{

static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == sizeof(std::uint32_t));
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(std::uint64_t));
static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big);
static_assert(std::numeric_limits<std::size_t>::digits == std::numeric_limits<std::uint64_t>::digits);

template <class T, class... Ts>
concept one_of = (std::same_as<T, Ts> || ...);

template <class T>
concept schema_unsigned = one_of<T, std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t>;

template <class T>
concept schema_signed = one_of<T, std::int8_t, std::int16_t, std::int32_t, std::int64_t>;

template <class T>
concept schema_null = std::same_as<T, std::nullptr_t> || std::same_as<T, std::monostate>;

// An enumeration whose underlying type is fixed, so that every value of that type is a value of the
// enumeration. It stands on the wire as the integer of its underlying type.
template <class T>
concept schema_enumeration = std::is_enum_v<T> && requires { T{0}; } &&
                             (schema_unsigned<std::underlying_type_t<T>> || schema_signed<std::underlying_type_t<T>>);

template <class T> struct type_on_the_wire : std::type_identity<T> {
};
template <schema_enumeration T> struct type_on_the_wire<T> : std::underlying_type<T> {
};
template <class T> using type_on_the_wire_t = typename type_on_the_wire<T>::type;

template <class T>
concept schema_float16 =
#if defined(__STDCPP_FLOAT16_T__)
    std::same_as<T, std::float16_t>;
#else
    false;
#endif

template <class T>
concept schema_floating = floating_point<T> || schema_float16<T>;

template <class T>
concept schema_leaf = schema_unsigned<T> || schema_signed<T> || schema_floating<T> || boolean<T> || schema_null<T> ||
                      schema_enumeration<T>;

// Every struct and every class names a tag. A type with no tag does not compile where its tag number is read.
template <class T>
concept struct_with_a_tag = structure<T>;

static_assert(std::numeric_limits<std::chrono::sys_seconds::rep>::digits >= std::numeric_limits<std::int64_t>::digits);

// A type of the standard library that owns a tag, with content of a fixed size: a point in time in whole
// seconds (tag 1, RFC 8949 section 3.4.2) and a calendar date (tag 100, RFC 8943).
template <class T>
concept tagged_standard_type = std::same_as<T, std::chrono::sys_seconds> || std::same_as<T, std::chrono::year_month_day>;

// A type that is a tag and then its content, where the content is another type.
template <class T>
concept tagged_wrapper = is_a_tagged_item<T> || tagged_standard_type<T>;

inline constexpr std::uint64_t tag_of_an_epoch_based_time = 1;
inline constexpr std::uint64_t tag_of_the_days_since_the_epoch = 100;

template <class T> struct content_of {
};
template <std::uint64_t Number, class T> struct content_of<tagged_item<Number, T>> : std::type_identity<T> {
    static constexpr std::uint64_t number = Number;
};
template <> struct content_of<std::chrono::sys_seconds> : std::type_identity<std::int64_t> {
    static constexpr std::uint64_t number = tag_of_an_epoch_based_time;
};
template <> struct content_of<std::chrono::year_month_day> : std::type_identity<std::int32_t> {
    static constexpr std::uint64_t number = tag_of_the_days_since_the_epoch;
};
template <class T> using content_of_t = typename content_of<T>::type;

template <class T> constexpr std::uint64_t tag_number_of() noexcept
{
    if constexpr (struct_with_a_tag<T>) {
        return tag_number_of_the_struct<T>();
    } else {
        return content_of<T>::number;
    }
}

// The count of bytes of the tag head before the item of T; zero for a type with no tag.
template <class T> constexpr std::size_t size_of_the_tag_head_of() noexcept
{
    if constexpr (struct_with_a_tag<T> || tagged_wrapper<T>)
        return head_in_shortest_form(major_type::tag, tag_number_of<T>()).size;
    else
        return 0;
}

template <std::uint64_t Number> struct tag_head_with {
};
struct days_of_a_date {
};

// The counts of days that a std::chrono::year_month_day holds.
inline constexpr std::int64_t least_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::min() / std::chrono::January / 1}.time_since_epoch().count();
inline constexpr std::int64_t greatest_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::max() / std::chrono::December / 31}.time_since_epoch().count();
static_assert(std::in_range<std::int32_t>(least_days_of_a_date) && std::in_range<std::int32_t>(greatest_days_of_a_date));

inline constexpr const char *date_is_not_valid = "cbor: a std::chrono::year_month_day is no date of the calendar";

template <class T> inline constexpr bool is_a_std_array = false;
template <class E, std::size_t N> inline constexpr bool is_a_std_array<std::array<E, N>> = true;

template <class T> inline constexpr bool has_a_fixed_size = schema_leaf<T>;
template <class E, std::size_t N> inline constexpr bool has_a_fixed_size<std::array<E, N>> = has_a_fixed_size<E>;
template <tagged_standard_type T> inline constexpr bool has_a_fixed_size<T> = true;
template <std::uint64_t Number, class T>
inline constexpr bool has_a_fixed_size<tagged_item<Number, T>> = has_a_fixed_size<T>;
template <class T, std::size_t... I>
constexpr bool every_member_has_a_fixed_size(std::index_sequence<I...>) noexcept
{
    return (has_a_fixed_size<type_of_member<I, T>> && ...);
}
// A struct of the user, a std::pair or a std::tuple: a type with members that have a count and types.
template <class T>
concept record = structure<T> || is_a_pair_or_a_tuple<T>;

template <record T>
inline constexpr bool has_a_fixed_size<T> =
    every_member_has_a_fixed_size<T>(std::make_index_sequence<count_of_members<T>>{});

template <class T> inline constexpr bool is_a_schema_type = schema_leaf<T>;
template <text_string T> inline constexpr bool is_a_schema_type<T> = true;
template <tagged_standard_type T> inline constexpr bool is_a_schema_type<T> = true;
template <std::uint64_t Number, class T>
inline constexpr bool is_a_schema_type<tagged_item<Number, T>> = is_a_schema_type<T>;
template <> inline constexpr bool is_a_schema_type<std::span<const std::byte>> = true;
template <class E, class A>
inline constexpr bool is_a_schema_type<std::vector<E, A>> =
    std::same_as<E, std::byte> || (!std::same_as<E, bool> && is_a_schema_type<E>);
template <class E, std::size_t N> inline constexpr bool is_a_schema_type<std::array<E, N>> = is_a_schema_type<E>;


// An optional is null or its value, so the value itself must not be null or an optional.
template <class T>
inline constexpr bool is_a_schema_type<std::optional<T>> = is_a_schema_type<T> && !is_an_optional<T> && !schema_null<T>;
// The index of the alternative stands on the wire as a uint8.
template <class... Ts>
inline constexpr bool is_a_schema_type<std::variant<Ts...>> =
    (is_a_schema_type<Ts> && ...) && std::in_range<std::uint8_t>(sizeof...(Ts));
// A NaN breaks the order that a sorted map requires, and 0.0 and -0.0 are two keys on the wire and one in
// C++, so a key is no floating-point number.
template <map T>
inline constexpr bool is_a_schema_type<T> = is_a_schema_type<typename T::key_type> &&
                                            is_a_schema_type<typename T::mapped_type> &&
                                            !schema_floating<typename T::key_type>;

// A set of the standard library whose insert says whether the element is new. A set over a sorted
// container is not taken: a fill of one element at a time takes quadratic time for an input in descending
// order.
template <class T>
concept schema_set = requires(T &value, typename T::key_type key) {
    requires std::same_as<typename T::key_type, typename T::value_type>;
    { value.insert(std::move(key)).second } -> std::convertible_to<bool>;
    value.clear();
    value.size();
} && !requires { typename T::container_type; } && !map<T>;

template <schema_set T>
inline constexpr bool is_a_schema_type<T> = is_a_schema_type<typename T::key_type> && !schema_floating<typename T::key_type>;

template <class T>
concept set_of_fixed_elements = schema_set<T> && has_a_fixed_size<typename T::key_type>;

// Tag 258 marks an array as a mathematical finite set (the CBOR sets specification, refs/cbor-sets.txt).
inline constexpr std::uint64_t tag_of_a_set = 258;
inline constexpr std::size_t size_of_the_tag_head_of_a_set = head_in_shortest_form(major_type::tag, tag_of_a_set).size;

template <class T>
concept map_of_fixed_pairs = map<T> && has_a_fixed_size<typename T::key_type> && has_a_fixed_size<typename T::mapped_type>;

// A std::vector or a std::array whose elements have a dynamic size: a pair of a table of offsets and the
// elements.
template <class T>
concept sequence_of_dynamic_elements = (is_a_vector<T> || is_a_std_array<T>) && !byte_string<T> &&
                                       !has_a_fixed_size<std::ranges::range_value_t<T>>;
template <class T, std::size_t... I>
constexpr bool every_member_is_a_schema_type(std::index_sequence<I...>) noexcept
{
    return (is_a_schema_type<type_of_member<I, T>> && ...);
}
template <record T>
inline constexpr bool is_a_schema_type<T> =
    every_member_is_a_schema_type<T>(std::make_index_sequence<count_of_members<T>>{});

template <class T>
concept schema_struct = structure<T> && is_a_schema_type<T> && std::default_initializable<T>;

// A std::pair or a std::tuple with an element of dynamic size: an array of its elements in the order of
// their declaration, with no table. A bench showed this layout to be the faster one for a few elements, and
// the layout with a jump table to be the faster one for a struct of many members.
template <class T>
concept tuple_in_order = is_a_pair_or_a_tuple<T> && !has_a_fixed_size<T>;

template <class T>
concept schema_struct_of_fixed_size = schema_struct<T> && has_a_fixed_size<T>;

template <class T>
concept schema_struct_of_dynamic_size = schema_struct<T> && !has_a_fixed_size<T>;

template <std::size_t Count> struct array_of {
};

inline constexpr std::size_t size_of_an_offset = rfc8949::size_of_initial_byte + sizeof(std::uint32_t);

// The element of a typed array of RFC 8746: an integer of a fixed width, a float or a double.
template <class E>
concept typed_array_element = schema_unsigned<E> || schema_signed<E> || schema_floating<E>;

template <class T>
concept typed_std_array = is_a_std_array<T> && typed_array_element<typename T::value_type>;

template <class T>
concept typed_vector = is_a_vector<T> && typed_array_element<typename T::value_type>;

template <class E, std::size_t Count> struct typed_array_of {
};

// RFC 8746 section 2.1: the low eight bits of the tag are the fields 0b010, f, s, e and ll.
inline constexpr unsigned constant_bits_of_a_typed_array = 0b010U << 5U;
inline constexpr unsigned place_of_the_field_f = 4;
inline constexpr unsigned place_of_the_field_s = 3;
inline constexpr unsigned place_of_the_field_e = 2;

// The count of bits by which the count of bytes is shifted to give the count of elements: f + ll.
template <typed_array_element E>
inline constexpr unsigned shift_of_a_typed_array = static_cast<unsigned>(std::countr_zero(sizeof(E)));

// The library writes each element wider than one byte in little endian, on every host.
template <typed_array_element E> constexpr std::uint8_t tag_of_a_typed_array() noexcept
{
    const unsigned f = schema_floating<E> ? 1 : 0;
    const unsigned s = schema_signed<E> ? 1 : 0;
    const unsigned e = sizeof(E) > 1 ? 1 : 0;
    const unsigned ll = shift_of_a_typed_array<E> - f;
    return static_cast<std::uint8_t>(constant_bits_of_a_typed_array | (f << place_of_the_field_f) |
                                     (s << place_of_the_field_s) | (e << place_of_the_field_e) | ll);
}

template <typed_array_element E>
inline constexpr std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(std::uint8_t)> tag_head_of_a_typed_array =
    head_in_native_width(major_type::tag, tag_of_a_typed_array<E>());

inline constexpr std::size_t size_of_the_tag_head_of_a_typed_array = rfc8949::size_of_initial_byte + sizeof(std::uint8_t);
inline constexpr std::size_t size_of_the_heads_of_a_typed_vector = size_of_the_tag_head_of_a_typed_array + size_of_an_offset;

template <typed_std_array T>
inline constexpr std::size_t size_of_the_bytes_of_a_typed_std_array = std::tuple_size_v<T> * sizeof(typename T::value_type);

template <typed_std_array T>
inline constexpr std::size_t size_of_the_heads_of_a_typed_std_array =
    size_of_the_tag_head_of_a_typed_array +
    head_in_shortest_form(major_type::byte_string, size_of_the_bytes_of_a_typed_std_array<T>).size;

template <class E> struct bits_of : std::make_unsigned<E> {
};
template <> struct bits_of<float> : std::type_identity<std::uint32_t> {
};
template <> struct bits_of<double> : std::type_identity<std::uint64_t> {
};
#if defined(__STDCPP_FLOAT16_T__)
template <> struct bits_of<std::float16_t> : std::type_identity<std::uint16_t> {
};
#endif

template <typed_array_element E> constexpr std::array<std::byte, sizeof(E)> little_endian_bytes_of(E value) noexcept
{
    using bits = typename bits_of<E>::type;
    bits native{};
    if constexpr (schema_floating<E>)
        native = std::bit_cast<bits>(value);
    else
        native = static_cast<bits>(value);
    return std::bit_cast<std::array<std::byte, sizeof(E)>>(std::endian::native == std::endian::little ? native
                                                                                                       : std::byteswap(native));
}

template <typed_array_element E, byte B> constexpr E from_little_endian(std::span<const B, sizeof(E)> bytes) noexcept
{
    using bits = typename bits_of<E>::type;
    std::array<B, sizeof(E)> copied{};
    std::ranges::copy(bytes, copied.begin());
    const bits loaded = std::bit_cast<bits>(copied);
    const bits native = std::endian::native == std::endian::little ? loaded : std::byteswap(loaded);
    if constexpr (schema_floating<E>)
        return std::bit_cast<E>(native);
    else
        return static_cast<E>(native);
}

// Fills `elements` from the first bytes of `content`, which holds at least as many bytes as the elements take.
template <typed_array_element E, byte B>
constexpr void copy_the_elements_from(std::span<const B> content, std::span<E> elements) noexcept
{
    const auto one_by_one = [&] {
        for (auto [element, bytes] : std::views::zip(elements, content | std::views::chunk(sizeof(E))))
            element = from_little_endian<E>(std::span<const B>{bytes}.template first<sizeof(E)>());
    };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            std::ranges::copy(view_as<std::byte>(content.first(elements.size_bytes())),
                              std::as_writable_bytes(elements).begin());
        else
            one_by_one();
    }
}

template <class S, typed_array_element E> constexpr void put_the_elements(S &sink, std::span<const E> elements)
{
    const auto one_by_one = [&] {
        for (const E element : elements)
            sink.put(little_endian_bytes_of(element));
    };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            sink.put(std::as_bytes(elements));
        else
            one_by_one();
    }
}

template <class T> constexpr std::size_t encoded_size_of() noexcept;


template <class M> constexpr std::size_t size_among_the_fixed_members() noexcept
{
    if constexpr (has_a_fixed_size<M>)
        return encoded_size_of<M>();
    else
        return 0;
}

template <class M> constexpr std::size_t size_in_the_jump_table() noexcept
{
    return has_a_fixed_size<M> ? 0 : size_of_an_offset;
}

template <class T, std::size_t... I>
constexpr std::size_t sum_of_the_sizes_of_fixed_members(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + size_among_the_fixed_members<type_of_member<I, T>>());
}

template <class T, std::size_t... I> constexpr std::size_t size_of_the_jump_table(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + size_in_the_jump_table<type_of_member<I, T>>());
}

template <class T, std::size_t... I> constexpr std::size_t count_of_dynamic_members(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + (has_a_fixed_size<type_of_member<I, T>> ? 0 : 1));
}

// A dynamic member is two items of the array of its struct: its entry in the jump table and the member.
template <class T> constexpr std::size_t count_of_items_of_the_struct() noexcept
{
    return count_of_members<T> + count_of_dynamic_members<T>(std::make_index_sequence<count_of_members<T>>{});
}

template <class T> constexpr std::size_t size_of_the_head_of_the_array() noexcept
{
    return head_in_shortest_form(major_type::array, count_of_items_of_the_struct<T>()).size;
}

// The head of the array, the fixed members and the jump table of a struct: the bytes whose places the
// compiler knows.
template <class T> constexpr std::size_t size_of_the_fixed_part() noexcept
{
    const auto every_member = std::make_index_sequence<count_of_members<T>>{};
    return size_of_the_tag_head_of<T>() + size_of_the_head_of_the_array<T>() +
           sum_of_the_sizes_of_fixed_members<T>(every_member) + size_of_the_jump_table<T>(every_member);
}

template <class T> constexpr std::size_t encoded_size_of() noexcept
{
    if constexpr (boolean<T> || schema_null<T>)
        return rfc8949::size_of_initial_byte;
    else if constexpr (schema_leaf<T>)
        return rfc8949::size_of_initial_byte + sizeof(T);
    else if constexpr (tagged_wrapper<T>)
        return size_of_the_tag_head_of<T>() + encoded_size_of<content_of_t<T>>();
    else if constexpr (typed_std_array<T>)
        return size_of_the_heads_of_a_typed_std_array<T> + size_of_the_bytes_of_a_typed_std_array<T>;
    else if constexpr (is_a_std_array<T>)
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               std::tuple_size_v<T> * encoded_size_of<typename T::value_type>();
    else
        return size_of_the_fixed_part<T>();
}

template <class T, std::size_t I> constexpr std::size_t offset_of_the_element() noexcept
{
    return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size + I * encoded_size_of<typename T::value_type>();
}

// The place of a fixed member, or the place of the entry of a dynamic member in the jump table.
template <class T, std::size_t I> constexpr std::size_t offset_of_the_member() noexcept
{
    const std::size_t heads = size_of_the_tag_head_of<T>() + size_of_the_head_of_the_array<T>();
    const std::size_t fixed_members_before = heads + sum_of_the_sizes_of_fixed_members<T>(std::make_index_sequence<I>{});
    if constexpr (has_a_fixed_size<type_of_member<I, T>>)
        return fixed_members_before;
    else
        return heads +
               sum_of_the_sizes_of_fixed_members<T>(std::make_index_sequence<count_of_members<T>>{}) +
               size_of_the_jump_table<T>(std::make_index_sequence<I>{});
}

template <std::size_t At> using place_at = std::integral_constant<std::size_t, At>;

// Calls give(what, place) for the head of each array, for each leaf and for each entry of a jump table in the
// fixed part of T, in the order of the members, and stops at the first call that gives false.
template <class T, std::size_t At, class Give> constexpr bool visit_the_layout(Give &give)
{
    if constexpr (schema_leaf<T>) {
        return give(std::type_identity<T>{}, place_at<At>{});
    } else if constexpr (tagged_wrapper<T>) {
        constexpr std::size_t place_of_the_content = At + size_of_the_tag_head_of<T>();
        if (!give(tag_head_with<tag_number_of<T>()>{}, place_at<At>{}) ||
            !visit_the_layout<content_of_t<T>, place_of_the_content>(give))
            return false;
        if constexpr (std::same_as<T, std::chrono::year_month_day>)
            return give(days_of_a_date{}, place_at<place_of_the_content>{});
        else
            return true;
    } else if constexpr (typed_std_array<T>) {
        return give(typed_array_of<typename T::value_type, std::tuple_size_v<T>>{}, place_at<At>{});
    } else if constexpr (is_a_std_array<T>) {
        if (!give(array_of<std::tuple_size_v<T>>{}, place_at<At>{}))
            return false;
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (visit_the_layout<typename T::value_type, At + offset_of_the_element<T, I>()>(give) && ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        if constexpr (struct_with_a_tag<T>) {
            if (!give(tag_head_with<tag_number_of<T>()>{}, place_at<At>{}))
                return false;
        }
        if (!give(array_of<count_of_items_of_the_struct<T>()>{}, place_at<At + size_of_the_tag_head_of<T>()>{}))
            return false;
        const auto visit_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                return visit_the_layout<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(give);
            else
                return give(std::type_identity<std::uint32_t>{}, place_at<At + offset_of_the_member<T, I>()>{});
        };
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (visit_the_member(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <std::size_t At, std::size_t Size, byte B, std::size_t N>
constexpr std::span<const B, Size> part(std::span<const B, N> all) noexcept
{
    return all.template subspan<At, Size>();
}

template <std::size_t At, byte B, std::size_t N> constexpr std::uint8_t byte_at(std::span<const B, N> all) noexcept
{
    return to_uint8(part<At, rfc8949::size_of_initial_byte>(all).front());
}

template <std::unsigned_integral U, std::size_t At, byte B, std::size_t N>
constexpr U argument_after_the_head_at(std::span<const B, N> all) noexcept
{
    std::array<B, sizeof(U)> in_network_byte_order{};
    std::ranges::copy(part<At + rfc8949::size_of_initial_byte, sizeof(U)>(all), in_network_byte_order.begin());
    const U loaded = std::bit_cast<U>(in_network_byte_order);
    return std::endian::native == std::endian::little ? std::byteswap(loaded) : loaded;
}

inline constexpr std::uint8_t bit_of_the_negative_major_type =
    std::uint8_t{1} << rfc8949::bits_of_additional_information;
inline constexpr std::uint8_t every_bit = std::numeric_limits<std::uint8_t>::max();

template <schema_leaf T> constexpr std::uint8_t head_of() noexcept
{
    if constexpr (schema_null<T>)
        return to_uint8(data_item_of(nullptr).front());
    else if constexpr (schema_float16<T>)
        return to_uint8(head_in_native_width(major_type::simple_or_float, std::uint16_t{0}).front());
    else
        return to_uint8(data_item_of(type_on_the_wire_t<T>{}).front());
}

// The bits of the head that are the same for every value of T. A signed integer has the head of major type 0
// or 1, and a bool is false or true, so one bit of each is free.
template <schema_leaf T> constexpr std::uint8_t mask_of_the_head_of() noexcept
{
    if constexpr (schema_signed<type_on_the_wire_t<T>>)
        return every_bit ^ bit_of_the_negative_major_type;
    else if constexpr (boolean<T>)
        return every_bit ^ (rfc8949::information_of_false ^ rfc8949::information_of_true);
    else
        return every_bit;
}

template <byte B, std::size_t N> struct heads_are_compared {
    std::span<const B, N> all;
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        return (byte_at<At>(all) & mask_of_the_head_of<T>()) == head_of<T>();
    }
    template <std::size_t Count, std::size_t At> constexpr bool operator()(array_of<Count>, place_at<At>) const noexcept
    {
        const shortest_head expected = head_in_shortest_form(major_type::array, Count);
        return std::ranges::equal(expected.used(), all.subspan(At, expected.size), [](std::byte e, B found) {
            return std::to_integer<std::uint8_t>(e) == to_uint8(found);
        });
    }
    template <class E, std::size_t Count, std::size_t At>
    constexpr bool operator()(typed_array_of<E, Count>, place_at<At>) const noexcept
    {
        using T = std::array<E, Count>;
        const shortest_head of_the_bytes =
            head_in_shortest_form(major_type::byte_string, size_of_the_bytes_of_a_typed_std_array<T>);
        const auto is_the_byte = [](std::byte e, B found) { return std::to_integer<std::uint8_t>(e) == to_uint8(found); };
        return std::ranges::equal(tag_head_of_a_typed_array<E>,
                                  part<At, size_of_the_tag_head_of_a_typed_array>(all), is_the_byte) &&
               std::ranges::equal(of_the_bytes.used(),
                                  all.subspan(At + size_of_the_tag_head_of_a_typed_array, of_the_bytes.size), is_the_byte);
    }
    template <std::uint64_t Number, std::size_t At>
    constexpr bool operator()(tag_head_with<Number>, place_at<At>) const noexcept
    {
        const shortest_head expected = head_in_shortest_form(major_type::tag, Number);
        return std::ranges::equal(expected.used(), all.subspan(At, expected.size), [](std::byte e, B found) {
            return std::to_integer<std::uint8_t>(e) == to_uint8(found);
        });
    }
    template <std::size_t At> constexpr bool operator()(days_of_a_date, place_at<At>) const noexcept { return true; }
};

template <byte B, std::size_t N> struct arguments_are_held_against_their_types {
    std::span<const B, N> all;
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        if constexpr (schema_signed<type_on_the_wire_t<T>>)
            return std::in_range<type_on_the_wire_t<T>>(
                argument_after_the_head_at<std::make_unsigned_t<type_on_the_wire_t<T>>, At>(all));
        else
            return true;
    }
    template <std::size_t Count, std::size_t At> constexpr bool operator()(array_of<Count>, place_at<At>) const noexcept
    {
        return true;
    }
    template <class E, std::size_t Count, std::size_t At>
    constexpr bool operator()(typed_array_of<E, Count>, place_at<At>) const noexcept
    {
        return true;
    }
    template <std::uint64_t Number, std::size_t At>
    constexpr bool operator()(tag_head_with<Number>, place_at<At>) const noexcept
    {
        return true;
    }
    template <std::size_t At> constexpr bool operator()(days_of_a_date, place_at<At>) const noexcept
    {
        using argument = std::uint32_t;
        const std::int64_t magnitude = argument_after_the_head_at<argument, At>(all);
        const bool is_negative = (byte_at<At>(all) & bit_of_the_negative_major_type) != 0;
        const std::int64_t days = is_negative ? -magnitude - 1 : magnitude;
        return days >= least_days_of_a_date && days <= greatest_days_of_a_date;
    }
};

// Wraps a check so that the place of the first item that fails it is kept.
template <class Check> struct first_place_that_fails {
    Check check;
    std::size_t found = 0;
    template <class What, std::size_t At> constexpr bool operator()(What what, place_at<At> at) noexcept
    {
        found = At;
        return check(what, at);
    }
};

template <class T, std::size_t At, byte B, std::size_t N> constexpr void load(std::span<const B, N> all, T &value) noexcept
{
    if constexpr (schema_enumeration<T>) {
        std::underlying_type_t<T> integer{};
        load<std::underlying_type_t<T>, At>(all, integer);
        value = static_cast<T>(integer);
    } else if constexpr (schema_unsigned<T>) {
        value = argument_after_the_head_at<T, At>(all);
    } else if constexpr (schema_signed<T>) {
        using argument = std::make_unsigned_t<T>;
        const argument found = argument_after_the_head_at<argument, At>(all);
        const bool is_negative = (byte_at<At>(all) & bit_of_the_negative_major_type) != 0;
        value = static_cast<T>(is_negative ? static_cast<argument>(~found) : found);
    } else if constexpr (std::same_as<T, float>) {
        value = std::bit_cast<float>(argument_after_the_head_at<std::uint32_t, At>(all));
    } else if constexpr (std::same_as<T, double>) {
        value = std::bit_cast<double>(argument_after_the_head_at<std::uint64_t, At>(all));
    } else if constexpr (schema_float16<T>) {
        value = std::bit_cast<T>(argument_after_the_head_at<std::uint16_t, At>(all));
    } else if constexpr (is_a_tagged_item<T>) {
        load<content_of_t<T>, At + size_of_the_tag_head_of<T>()>(all, value.content);
    } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        std::int64_t seconds{};
        load<std::int64_t, At + size_of_the_tag_head_of<T>()>(all, seconds);
        value = T{std::chrono::seconds{seconds}};
    } else if constexpr (std::same_as<T, std::chrono::year_month_day>) {
        // The checked mode has refused a count outside of the dates; the trusted mode gives the nearest date.
        std::int32_t days{};
        load<std::int32_t, At + size_of_the_tag_head_of<T>()>(all, days);
        value = T{std::chrono::sys_days{
            std::chrono::days{std::clamp(std::int64_t{days}, least_days_of_a_date, greatest_days_of_a_date)}}};
    } else if constexpr (boolean<T>) {
        value = byte_at<At>(all) == head_of<bool>() + (rfc8949::information_of_true - rfc8949::information_of_false);
    } else if constexpr (schema_null<T>) {
        value = T{};
    } else if constexpr (typed_std_array<T>) {
        copy_the_elements_from(
            std::span<const B>{part<At + size_of_the_heads_of_a_typed_std_array<T>, size_of_the_bytes_of_a_typed_std_array<T>>(all)},
            std::span<typename T::value_type>{value});
    } else if constexpr (is_a_std_array<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (load<typename T::value_type, At + offset_of_the_element<T, I>()>(all, std::get<I>(value)), ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        const auto load_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                load<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(all, member<I>(value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (load_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

// The count of days of a date that is ok lies inside an int32; the clamp gives the type its check.
constexpr std::int32_t saturating_days(std::int64_t days) noexcept
{
    return static_cast<std::int32_t>(std::clamp(days, least_days_of_a_date, greatest_days_of_a_date));
}

template <class T, std::size_t At, std::size_t N> constexpr void store(std::span<std::byte, N> out, const T &value)
{
    if constexpr (schema_enumeration<T>) {
        store<std::underlying_type_t<T>, At>(out, std::to_underlying(value));
    } else if constexpr (schema_null<T>) {
        std::ranges::copy(data_item_of(nullptr), out.template subspan<At, encoded_size_of<T>()>().begin());
    } else if constexpr (schema_float16<T>) {
        std::ranges::copy(head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint16_t>(value)),
                          out.template subspan<At, encoded_size_of<T>()>().begin());
    } else if constexpr (tagged_wrapper<T>) {
        constexpr std::size_t size_of_the_tag_head = size_of_the_tag_head_of<T>();
        std::ranges::copy(head_in_shortest_form(major_type::tag, tag_number_of<T>()).used(),
                          out.template subspan<At, size_of_the_tag_head>().begin());
        if constexpr (is_a_tagged_item<T>) {
            store<content_of_t<T>, At + size_of_the_tag_head>(out, value.content);
        } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
            store<std::int64_t, At + size_of_the_tag_head>(out, std::int64_t{value.time_since_epoch().count()});
        } else {
            if (!value.ok()) [[unlikely]]
                throw_invalid_argument(date_is_not_valid);
            store<std::int32_t, At + size_of_the_tag_head>(
                out, saturating_days(std::chrono::sys_days{value}.time_since_epoch().count()));
        }
    } else if constexpr (schema_leaf<T>) {
        std::ranges::copy(data_item_of(value), out.template subspan<At, encoded_size_of<T>()>().begin());
    } else if constexpr (typed_std_array<T>) {
        using E = typename T::value_type;
        constexpr std::size_t size_of_the_bytes = size_of_the_bytes_of_a_typed_std_array<T>;
        constexpr std::size_t size_of_the_heads = size_of_the_heads_of_a_typed_std_array<T>;
        const shortest_head of_the_bytes = head_in_shortest_form(major_type::byte_string, size_of_the_bytes);
        std::ranges::copy(tag_head_of_a_typed_array<E>,
                          out.template subspan<At, size_of_the_tag_head_of_a_typed_array>().begin());
        std::ranges::copy(of_the_bytes.used(),
                          out.template subspan<At + size_of_the_tag_head_of_a_typed_array,
                                               size_of_the_heads - size_of_the_tag_head_of_a_typed_array>()
                              .begin());
        for (auto [element, bytes] : std::views::zip(
                 value, out.template subspan<At + size_of_the_heads, size_of_the_bytes>() | std::views::chunk(sizeof(E))))
            std::ranges::copy(little_endian_bytes_of(element), std::ranges::begin(bytes));
    } else if constexpr (is_a_std_array<T>) {
        const shortest_head head = head_in_shortest_form(major_type::array, std::tuple_size_v<T>);
        std::ranges::copy(head.used(), out.template subspan<At, offset_of_the_element<T, 0>()>().begin());
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store<typename T::value_type, At + offset_of_the_element<T, I>()>(out, std::get<I>(value)), ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        constexpr std::size_t size_of_the_tag_head = size_of_the_tag_head_of<T>();
        if constexpr (struct_with_a_tag<T>)
            std::ranges::copy(head_in_shortest_form(major_type::tag, tag_number_of<T>()).used(),
                              out.template subspan<At, size_of_the_tag_head>().begin());
        const shortest_head head = head_in_shortest_form(major_type::array, count_of_items_of_the_struct<T>());
        std::ranges::copy(head.used(),
                          out.template subspan<At + size_of_the_tag_head, size_of_the_head_of_the_array<T>()>().begin());
        const auto store_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                store<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(out, member<I>(value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T>
    requires has_a_fixed_size<T>
constexpr std::array<std::byte, encoded_size_of<T>()> encoded(const T &value)
{
    std::array<std::byte, encoded_size_of<T>()> bytes{};
    store<T, 0>(std::span{bytes}, value);
    return bytes;
}

template <class T, byte B, std::size_t N>
[[gnu::cold]] constexpr decode_result find_the_error_of_the_layout(std::span<const B, N> all) noexcept
{
    first_place_that_fails<heads_are_compared<B, N>> heads{{all}};
    if (!visit_the_layout<T, 0>(heads))
        return {heads.found, errc::incorrect_type};
    first_place_that_fails<arguments_are_held_against_their_types<B, N>> arguments{{all}};
    visit_the_layout<T, 0>(arguments);
    return {arguments.found, errc::value_out_of_range};
}

template <class T, byte B, std::size_t N> constexpr bool the_layout_is_the_one_of(std::span<const B, N> all) noexcept
{
    heads_are_compared<B, N> heads{all};
    arguments_are_held_against_their_types<B, N> arguments{all};
    return visit_the_layout<T, 0>(heads) && visit_the_layout<T, 0>(arguments);
}

// Loads the fixed members of T from the fixed part `all`, which starts at `place` of the message. Where
// the types are checked, it loads nothing when a head or a signed number is not the one that T states.
template <bool types_are_checked, class T, byte B, std::size_t N, class Report>
constexpr bool load_the_fixed_part(std::span<const B, N> all, T &value, [[maybe_unused]] std::size_t place,
                                   Report &report) noexcept
{
    if constexpr (types_are_checked) {
        if (!the_layout_is_the_one_of<T>(all)) [[unlikely]] {
            if constexpr (Report::is_wanted) {
                const decode_result inside = find_the_error_of_the_layout<T>(all);
                report(inside.ec, place + inside.offset);
            }
            return false;
        }
    }
    load<T, 0>(all, value);
    return true;
}

template <major_type Major>
inline constexpr std::uint8_t initial_byte_before_a_count_of_four_bytes =
    to_uint8(head_in_native_width(Major, std::uint32_t{0}).front());

inline constexpr std::size_t count_of_items_of_an_array_of_dynamic_elements = 2;
inline constexpr std::uint8_t initial_byte_of_an_array_of_dynamic_elements =
    to_uint8(head_in_shortest_form(major_type::array, count_of_items_of_an_array_of_dynamic_elements).bytes.front());
inline constexpr std::size_t size_before_the_table_of_an_array = rfc8949::size_of_initial_byte + size_of_an_offset;
inline constexpr std::size_t size_of_the_heads_of_an_array_of_dynamic_elements =
    size_before_the_table_of_an_array + size_of_an_offset;

// Reads the head of a text or of an array, whose length or count has four bytes.
template <bool types_are_checked, major_type Major, byte B, class Report>
constexpr cursor<B> read_a_count_of_four_bytes(cursor<B> at, std::uint32_t &count, std::span<const B> encoded,
                                               Report &report) noexcept
{
    [[maybe_unused]] const std::size_t place = encoded.size() - at.remaining();
    front_and_rest<B> item = split_at(std::move(at), size_of_an_offset);
    if (!item.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    const std::span<const B, size_of_an_offset> all = item.front.template first<size_of_an_offset>();
    if constexpr (types_are_checked) {
        if (byte_at<0>(all) != initial_byte_before_a_count_of_four_bytes<Major>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    count = argument_after_the_head_at<std::uint32_t, 0>(all);
    return std::move(item.rest);
}

template <bool types_are_checked, byte B, class T, class Report>
    requires has_a_fixed_size<T>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    const std::size_t place = encoded.size() - at.remaining();
    front_and_rest<B> item = split_at(std::move(at), size);
    if (!item.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if (!load_the_fixed_part<types_are_checked>(item.front.template first<size>(), value, place, report)) [[unlikely]]
        return {};
    return std::move(item.rest);
}

template <bool types_are_checked, byte B, string T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    std::uint32_t length = 0;
    [[maybe_unused]] const std::size_t place = encoded.size() - at.remaining();
    cursor<B> after_the_head =
        read_a_count_of_four_bytes<types_are_checked, major_type_of<T>>(std::move(at), length, encoded, report);
    if (!after_the_head) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), length);
    if (!content.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
#if defined(WITH_UTF8CHECKS)
    if constexpr (types_are_checked && is_a_checked_text_string<T>) {
        if (!is_valid_utf8(content.front)) [[unlikely]] {
            report(errc::invalid_utf8, place);
            return {};
        }
    }
#endif
    assign_string(value, content.front);
    return std::move(content.rest);
}

template <bool types_are_checked, byte B, class E, class A, class Report>
    requires has_a_fixed_size<E> && (!std::same_as<E, std::byte>) && (!typed_array_element<E>)
constexpr cursor<B> read_schema(cursor<B> at, std::vector<E, A> &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = encoded_size_of<E>();
    std::uint32_t count = 0;
    cursor<B> after_the_head =
        read_a_count_of_four_bytes<types_are_checked, major_type::array>(std::move(at), count, encoded, report);
    if (!after_the_head) [[unlikely]]
        return {};
    const std::size_t place = encoded.size() - after_the_head.remaining();
    front_and_rest<B> content =
        split_at(std::move(after_the_head), saturating_mul(std::uint64_t{count}, std::uint64_t{size}));
    if (!content.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    value.resize(count);
    for (auto [element, bytes] : std::views::zip(value, content.front | std::views::chunk(size))) {
        const std::span<const B> of_the_element{bytes};
        const std::size_t place_of_the_element =
            place + static_cast<std::size_t>(std::ranges::distance(content.front.begin(), of_the_element.begin()));
        if (!load_the_fixed_part<types_are_checked>(of_the_element.template first<size>(), element,
                                                    place_of_the_element, report)) [[unlikely]]
            return {};
    }
    return std::move(content.rest);
}

// A typed array of RFC 8746: a tag, then one byte string that holds the elements in little endian. The
// checked mode refuses a length that is no whole count of elements. The trusted mode takes the whole length
// with the bounds check and reads the elements that fit.
template <bool types_are_checked, byte B, typed_array_element E, class A, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::vector<E, A> &value, std::span<const B> encoded, Report &report)
{
    [[maybe_unused]] const std::size_t place = encoded.size() - at.remaining();
    front_and_rest<B> tag = split_at(std::move(at), size_of_the_tag_head_of_a_typed_array);
    if (!tag.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if constexpr (types_are_checked) {
        const bool is_the_tag = std::ranges::equal(tag_head_of_a_typed_array<E>, tag.front, [](std::byte e, B found) {
            return std::to_integer<std::uint8_t>(e) == to_uint8(found);
        });
        if (!is_the_tag) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    std::uint32_t length = 0;
    cursor<B> after_the_head = read_a_count_of_four_bytes<types_are_checked, major_type::byte_string>(
        std::move(tag.rest), length, encoded, report);
    if (!after_the_head) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), length);
    if (!content.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    const std::uint32_t count = length >> shift_of_a_typed_array<E>;
    if constexpr (types_are_checked) {
        if ((count << shift_of_a_typed_array<E>) != length) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    value.resize(count);
    copy_the_elements_from(content.front, std::span<E>{value});
    return std::move(content.rest);
}

// Both modes demand that each element starts where the element before it ended. So a full read takes each
// byte of the message once, and a small message never fills a large value. A std::array has a count that the
// type states, and both modes demand it, because the array has that many places.
template <bool types_are_checked, byte B, sequence_of_dynamic_elements T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    const std::size_t remaining_at_the_start = at.remaining();
    [[maybe_unused]] const std::size_t place = encoded.size() - remaining_at_the_start;
    front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if constexpr (types_are_checked) {
        if (to_uint8(initial.front.front()) != initial_byte_of_an_array_of_dynamic_elements) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    std::uint32_t count = 0;
    cursor<B> after_the_count = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
        std::move(initial.rest), count, encoded, report);
    if (!after_the_count) [[unlikely]]
        return {};
    const std::size_t place_of_the_table = encoded.size() - after_the_count.remaining();
    front_and_rest<B> table = split_at(std::move(after_the_count),
                                       saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_an_offset}));
    if (!table.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    [[maybe_unused]] const std::size_t place_of_the_second_count = encoded.size() - table.rest.remaining();
    std::uint32_t count_of_elements = 0;
    cursor<B> next = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
        std::move(table.rest), count_of_elements, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if constexpr (types_are_checked) {
        if (count_of_elements != count) [[unlikely]] {
            report(errc::incorrect_type, place_of_the_second_count);
            return {};
        }
    }
    if constexpr (is_a_vector<T>) {
        value.resize(count);
    } else {
        if (count != std::tuple_size_v<T>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    for (auto [element, bytes] : std::views::zip(value, table.front | std::views::chunk(size_of_an_offset))) {
        const std::span<const B> of_the_entry{bytes};
        const std::span<const B, size_of_an_offset> entry = of_the_entry.template first<size_of_an_offset>();
        const bool has_the_head = !types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>();
        const std::size_t start_of_the_element = remaining_at_the_start - next.remaining();
        if (!has_the_head || argument_after_the_head_at<std::uint32_t, 0>(entry) != start_of_the_element) [[unlikely]] {
            report(errc::incorrect_type,
                   place_of_the_table +
                       static_cast<std::size_t>(std::ranges::distance(table.front.begin(), of_the_entry.begin())));
            return {};
        }
        next = read_schema<types_are_checked>(std::move(next), element, encoded, report);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

// A tagged item whose content has a dynamic size: the tag head, then the content.
template <bool types_are_checked, byte B, std::uint64_t Number, class T, class Report>
    requires(!has_a_fixed_size<T>)
constexpr cursor<B> read_schema(cursor<B> at, tagged_item<Number, T> &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_the_tag_head_of<tagged_item<Number, T>>();
    [[maybe_unused]] const std::size_t place = encoded.size() - at.remaining();
    front_and_rest<B> head = split_at(std::move(at), size);
    if (!head.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if constexpr (types_are_checked) {
        const heads_are_compared<B, size> heads{head.front.template first<size>()};
        if (!heads(tag_head_with<Number>{}, place_at<0>{})) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    return read_schema<types_are_checked>(std::move(head.rest), value.content, encoded, report);
}

// An optional is null or the item of its value. Which of the two stands there is data, so both modes compare
// the first byte with null.
template <bool types_are_checked, byte B, class T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::optional<T> &value, std::span<const B> encoded, Report &report)
{
    const std::size_t left = at.remaining();
    const std::span<const B> rest = split_at(std::move(at), left).front;
    front_and_rest<B> initial = split_at(start_at(rest), rfc8949::size_of_initial_byte);
    if (!initial.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if (to_uint8(initial.front.front()) == head_of<std::nullptr_t>()) {
        value.reset();
        return std::move(initial.rest);
    }
    return read_schema<types_are_checked>(start_at(rest), value.emplace(), encoded, report);
}

// A variant whose alternative its tag selects: every alternative is a struct or a cbor::tagged_item. It stands
// on the wire as the item of its alternative alone. A variant with another alternative (a number, a text, a type
// that the library tags itself) is an array of two with the index of the alternative.
template <class T> inline constexpr bool is_a_variant_selected_by_its_tags = false;
template <class... Ts>
inline constexpr bool is_a_variant_selected_by_its_tags<std::variant<Ts...>> =
    ((structure<Ts> || is_a_tagged_item<Ts>) && ...);

template <class... Ts> constexpr bool the_tags_of_the_alternatives_differ() noexcept
{
    std::array<std::uint64_t, sizeof...(Ts)> numbers{tag_number_of<Ts>()...};
    std::ranges::sort(numbers);
    return std::ranges::adjacent_find(numbers) == numbers.end();
}

template <class... Ts>
inline constexpr std::size_t size_of_the_longest_tag_head = std::max({size_of_the_tag_head_of<Ts>()...});

// The index of the alternative whose tag head, in its shortest form, the bytes start with, or the count of
// the alternatives where they start with none. Each compare first checks its bounds.
template <class... Ts, byte B> constexpr std::size_t alternative_of_the_tag_head(std::span<const B> item) noexcept
{
    std::size_t selected = sizeof...(Ts);
    const auto compare_the_head = [&]<std::size_t I>(std::in_place_index_t<I>) {
        using Alternative = std::tuple_element_t<I, std::tuple<Ts...>>;
        const shortest_head expected = head_in_shortest_form(major_type::tag, tag_number_of<Alternative>());
        front_and_rest<B> head = split_at(start_at(item), expected.size);
        if (head.rest && std::ranges::equal(expected.used(), head.front, [](std::byte e, B found) {
                return std::to_integer<std::uint8_t>(e) == to_uint8(found);
            }))
            selected = I;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (compare_the_head(std::in_place_index<I>), ...);
    }(std::index_sequence_for<Ts...>{});
    return selected;
}

inline constexpr std::size_t size_of_the_heads_of_a_variant =
    rfc8949::size_of_initial_byte + rfc8949::size_of_initial_byte + sizeof(std::uint8_t);
inline constexpr std::size_t place_of_the_index_of_a_variant = rfc8949::size_of_initial_byte;

// A variant is an array of two: the index of its alternative as a uint8, and the item of the alternative.
// The index selects the read that runs, so both modes refuse an index that the type does not have.
template <bool types_are_checked, byte B, class... Ts, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::variant<Ts...> &value, std::span<const B> encoded, Report &report)
{
    const std::size_t place = encoded.size() - at.remaining();
    if constexpr (is_a_variant_selected_by_its_tags<std::variant<Ts...>>) {
        static_assert(the_tags_of_the_alternatives_differ<Ts...>(),
                      "cbor: the tag selects the alternative of a std::variant, so no two alternatives have one tag number");
        // The tag selects the read that runs, so both modes compare it. An item that starts with the tag head
        // of no alternative is an incorrect type; bytes that end inside every tag head are the end of the bytes.
        const std::span<const B> item = bytes_left_at(std::move(at));
        const std::size_t selected = alternative_of_the_tag_head<Ts...>(item);
        if (selected == sizeof...(Ts)) [[unlikely]] {
            if (item.size() < size_of_the_longest_tag_head<Ts...>)
                report(errc::unexpected_end, encoded.size());
            else
                report(errc::incorrect_type, place);
            return {};
        }
        cursor<B> behind{};
        const auto read_the_alternative = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if (selected != I)
                return;
            auto *const held = std::get_if<I>(&value);
            behind = read_schema<types_are_checked>(start_at(item), held != nullptr ? *held : value.template emplace<I>(),
                                                    encoded, report);
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (read_the_alternative(std::in_place_index<I>), ...);
        }(std::index_sequence_for<Ts...>{});
        return behind;
    } else {
    front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads_of_a_variant);
    if (!heads.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    const std::span<const B, size_of_the_heads_of_a_variant> all =
        heads.front.template first<size_of_the_heads_of_a_variant>();
    if constexpr (types_are_checked) {
        if (byte_at<0>(all) != initial_byte_of_an_array_of_dynamic_elements ||
            byte_at<place_of_the_index_of_a_variant>(all) != head_of<std::uint8_t>()) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    const std::size_t index = argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(all);
    if (index >= sizeof...(Ts)) [[unlikely]] {
        report(errc::value_out_of_range, place + place_of_the_index_of_a_variant);
        return {};
    }
    cursor<B> next = std::move(heads.rest);
    const auto the_alternative_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if (index != I)
            return false;
        next = read_schema<types_are_checked>(std::move(next), value.template emplace<I>(), encoded, report);
        return true;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        static_cast<void>((the_alternative_is_read(std::in_place_index<I>) || ...));
    }(std::index_sequence_for<Ts...>{});
    return next;
    }
}

// A set is tag 258 on an array. With elements of fixed size the tag stands first; with elements of dynamic
// size the set is a pair of a table of offsets and the tagged array, as an array of dynamic elements is. An
// element that the set already holds is refused in both modes.
template <bool types_are_checked, byte B, schema_set T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using element_type = typename T::key_type;
    const std::size_t remaining_at_the_start = at.remaining();
    [[maybe_unused]] const std::size_t place = encoded.size() - remaining_at_the_start;
    value.clear();
    const auto after_the_tag_of_a_set = [&](cursor<B> from) -> cursor<B> {
        [[maybe_unused]] const std::size_t place_of_the_tag = encoded.size() - from.remaining();
        front_and_rest<B> tag = split_at(std::move(from), size_of_the_tag_head_of_a_set);
        if (!tag.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        if constexpr (types_are_checked) {
            const heads_are_compared<B, size_of_the_tag_head_of_a_set> heads{
                tag.front.template first<size_of_the_tag_head_of_a_set>()};
            if (!heads(tag_head_with<tag_of_a_set>{}, place_at<0>{})) [[unlikely]] {
                report(errc::incorrect_type, place_of_the_tag);
                return {};
            }
        }
        return std::move(tag.rest);
    };
    if constexpr (set_of_fixed_elements<T>) {
        constexpr std::size_t size = encoded_size_of<element_type>();
        cursor<B> after_the_tag = after_the_tag_of_a_set(std::move(at));
        if (!after_the_tag) [[unlikely]]
            return {};
        std::uint32_t count = 0;
        cursor<B> after_the_head = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
            std::move(after_the_tag), count, encoded, report);
        if (!after_the_head) [[unlikely]]
            return {};
        const std::size_t place_of_the_elements = encoded.size() - after_the_head.remaining();
        front_and_rest<B> content =
            split_at(std::move(after_the_head), saturating_mul(std::uint64_t{count}, std::uint64_t{size}));
        if (!content.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        for (const auto bytes : content.front | std::views::chunk(size)) {
            const std::span<const B> of_the_element{bytes};
            const std::size_t place_of_the_element =
                place_of_the_elements +
                static_cast<std::size_t>(std::ranges::distance(content.front.begin(), of_the_element.begin()));
            element_type element{};
            if (!load_the_fixed_part<types_are_checked>(of_the_element.template first<size>(), element,
                                                        place_of_the_element, report)) [[unlikely]]
                return {};
            if (!value.insert(std::move(element)).second) [[unlikely]] {
                report(errc::duplicate_key, place_of_the_element);
                return {};
            }
        }
        return std::move(content.rest);
    } else {
        front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
        if (!initial.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        if constexpr (types_are_checked) {
            if (to_uint8(initial.front.front()) != initial_byte_of_an_array_of_dynamic_elements) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        std::uint32_t count = 0;
        cursor<B> after_the_count = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
            std::move(initial.rest), count, encoded, report);
        if (!after_the_count) [[unlikely]]
            return {};
        const std::size_t place_of_the_table = encoded.size() - after_the_count.remaining();
        front_and_rest<B> table = split_at(std::move(after_the_count),
                                           saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_an_offset}));
        if (!table.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        cursor<B> at_the_second_count = after_the_tag_of_a_set(std::move(table.rest));
        if (!at_the_second_count) [[unlikely]]
            return {};
        [[maybe_unused]] const std::size_t place_of_the_second_count = encoded.size() - at_the_second_count.remaining();
        std::uint32_t count_of_elements = 0;
        cursor<B> next = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
            std::move(at_the_second_count), count_of_elements, encoded, report);
        if (!next) [[unlikely]]
            return {};
        if constexpr (types_are_checked) {
            if (count_of_elements != count) [[unlikely]] {
                report(errc::incorrect_type, place_of_the_second_count);
                return {};
            }
        }
        for (const auto bytes : table.front | std::views::chunk(size_of_an_offset)) {
            const std::span<const B> of_the_entry{bytes};
            const std::span<const B, size_of_an_offset> entry = of_the_entry.template first<size_of_an_offset>();
            const bool has_the_head = !types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>();
            const std::size_t start_of_the_element = remaining_at_the_start - next.remaining();
            if (!has_the_head || argument_after_the_head_at<std::uint32_t, 0>(entry) != start_of_the_element) [[unlikely]] {
                report(errc::incorrect_type,
                       place_of_the_table +
                           static_cast<std::size_t>(std::ranges::distance(table.front.begin(), of_the_entry.begin())));
                return {};
            }
            const std::size_t place_of_the_element = encoded.size() - next.remaining();
            element_type element{};
            next = read_schema<types_are_checked>(std::move(next), element, encoded, report);
            if (!next) [[unlikely]]
                return {};
            if (!value.insert(std::move(element)).second) [[unlikely]] {
                report(errc::duplicate_key, place_of_the_element);
                return {};
            }
        }
        return next;
    }
}

// A map of pairs of fixed size is a CBOR map whose pair i stands at a product. Any other map is a pair of a
// table of offsets and the CBOR map, as an array of dynamic elements is; both modes demand that each key
// starts where the pair before it ended. A key that the map already holds is refused in both modes.
template <bool types_are_checked, byte B, map T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using key_type = typename T::key_type;
    using mapped_type = typename T::mapped_type;
    value.clear();
    if constexpr (map_of_fixed_pairs<T>) {
        constexpr std::size_t size_of_the_key = encoded_size_of<key_type>();
        constexpr std::size_t size_of_the_mapped = encoded_size_of<mapped_type>();
        constexpr std::size_t size_of_a_pair = size_of_the_key + size_of_the_mapped;
        std::uint32_t count = 0;
        cursor<B> after_the_head =
            read_a_count_of_four_bytes<types_are_checked, major_type::map>(std::move(at), count, encoded, report);
        if (!after_the_head) [[unlikely]]
            return {};
        const std::size_t place = encoded.size() - after_the_head.remaining();
        front_and_rest<B> content = split_at(std::move(after_the_head),
                                             saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_a_pair}));
        if (!content.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        for (const auto bytes : content.front | std::views::chunk(size_of_a_pair)) {
            const std::span<const B> of_the_pair{bytes};
            const std::span<const B, size_of_a_pair> pair = of_the_pair.template first<size_of_a_pair>();
            const std::size_t place_of_the_pair =
                place + static_cast<std::size_t>(std::ranges::distance(content.front.begin(), of_the_pair.begin()));
            key_type key{};
            if (!load_the_fixed_part<types_are_checked>(pair.template first<size_of_the_key>(), key, place_of_the_pair,
                                                        report)) [[unlikely]]
                return {};
            const auto [position, is_new] = value.try_emplace(std::move(key));
            if (!is_new) [[unlikely]] {
                report(errc::duplicate_key, place_of_the_pair);
                return {};
            }
            if (!load_the_fixed_part<types_are_checked>(pair.template last<size_of_the_mapped>(), position->second,
                                                        place_of_the_pair + size_of_the_key, report)) [[unlikely]]
                return {};
        }
        return std::move(content.rest);
    } else {
        const std::size_t remaining_at_the_start = at.remaining();
        [[maybe_unused]] const std::size_t place = encoded.size() - remaining_at_the_start;
        front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
        if (!initial.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        if constexpr (types_are_checked) {
            if (to_uint8(initial.front.front()) != initial_byte_of_an_array_of_dynamic_elements) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        std::uint32_t count = 0;
        cursor<B> after_the_count = read_a_count_of_four_bytes<types_are_checked, major_type::array>(
            std::move(initial.rest), count, encoded, report);
        if (!after_the_count) [[unlikely]]
            return {};
        const std::size_t place_of_the_table = encoded.size() - after_the_count.remaining();
        front_and_rest<B> table = split_at(std::move(after_the_count),
                                           saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_an_offset}));
        if (!table.rest) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        [[maybe_unused]] const std::size_t place_of_the_second_count = encoded.size() - table.rest.remaining();
        std::uint32_t count_of_pairs = 0;
        cursor<B> next = read_a_count_of_four_bytes<types_are_checked, major_type::map>(
            std::move(table.rest), count_of_pairs, encoded, report);
        if (!next) [[unlikely]]
            return {};
        if constexpr (types_are_checked) {
            if (count_of_pairs != count) [[unlikely]] {
                report(errc::incorrect_type, place_of_the_second_count);
                return {};
            }
        }
        for (const auto bytes : table.front | std::views::chunk(size_of_an_offset)) {
            const std::span<const B> of_the_entry{bytes};
            const std::span<const B, size_of_an_offset> entry = of_the_entry.template first<size_of_an_offset>();
            const bool has_the_head = !types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>();
            const std::size_t start_of_the_key = remaining_at_the_start - next.remaining();
            if (!has_the_head || argument_after_the_head_at<std::uint32_t, 0>(entry) != start_of_the_key) [[unlikely]] {
                report(errc::incorrect_type,
                       place_of_the_table +
                           static_cast<std::size_t>(std::ranges::distance(table.front.begin(), of_the_entry.begin())));
                return {};
            }
            const std::size_t place_of_the_key = encoded.size() - next.remaining();
            key_type key{};
            next = read_schema<types_are_checked>(std::move(next), key, encoded, report);
            if (!next) [[unlikely]]
                return {};
            const auto [position, is_new] = value.try_emplace(std::move(key));
            if (!is_new) [[unlikely]] {
                report(errc::duplicate_key, place_of_the_key);
                return {};
            }
            next = read_schema<types_are_checked>(std::move(next), position->second, encoded, report);
            if (!next) [[unlikely]]
                return {};
        }
        return next;
    }
}

template <class T>
inline constexpr std::size_t size_of_the_head_of_a_tuple = head_in_shortest_form(major_type::array, count_of_members<T>).size;

template <bool types_are_checked, byte B, tuple_in_order T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_the_head_of_a_tuple<T>;
    [[maybe_unused]] const std::size_t place = encoded.size() - at.remaining();
    front_and_rest<B> head = split_at(std::move(at), size);
    if (!head.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if constexpr (types_are_checked) {
        const heads_are_compared<B, size> heads{head.front.template first<size>()};
        if (!heads(array_of<count_of_members<T>>{}, place_at<0>{})) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    cursor<B> next = std::move(head.rest);
    const auto the_element_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
        return static_cast<bool>(next);
    };
    const bool every_element_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_element_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_element_is_read) [[unlikely]]
        return {};
    return next;
}

// Both modes demand that each dynamic member starts where the bytes before it ended.
template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_the_fixed_part<T>();
    const std::size_t remaining_at_the_start = at.remaining();
    const std::size_t place = encoded.size() - remaining_at_the_start;
    front_and_rest<B> fixed = split_at(std::move(at), size);
    if (!fixed.rest) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    const std::span<const B, size> all = fixed.front.template first<size>();
    if (!load_the_fixed_part<types_are_checked>(all, value, place, report)) [[unlikely]]
        return {};
    cursor<B> next = std::move(fixed.rest);
    const auto the_member_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (has_a_fixed_size<type_of_member<I, T>>) {
            return true;
        } else {
            constexpr std::size_t place_of_the_entry = offset_of_the_member<T, I>();
            const std::size_t start_of_the_member = remaining_at_the_start - next.remaining();
            if (argument_after_the_head_at<std::uint32_t, place_of_the_entry>(all) != start_of_the_member) [[unlikely]] {
                report(errc::incorrect_type, place + place_of_the_entry);
                return false;
            }
            next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
            return static_cast<bool>(next);
        }
    };
    const bool every_member_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_member_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_member_is_read) [[unlikely]]
        return {};
    return next;
}

template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T>
constexpr decode_result decode_schema_from(std::span<const B> bytes, T &value)
{
    no_report quiet;
    const cursor<B> end = read_schema<types_are_checked>(start_at(bytes), value, bytes, quiet);
    if (!end) [[unlikely]] {
        value = T{};
        T probe{};
        report_of_the_error report;
        read_schema<types_are_checked>(start_at(bytes), probe, bytes, report);
        return report.found;
    }
    return {bytes.size() - end.remaining(), errc{}};
}

template <class T> constexpr std::uint64_t size_of_the_encoding(const T &value) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return encoded_size_of<T>();
    } else if constexpr (string<T>) {
        return saturating_add(std::uint64_t{size_of_an_offset}, std::uint64_t{value.size()});
    } else if constexpr (is_a_tagged_item<T>) {
        return saturating_add(std::uint64_t{size_of_the_tag_head_of<T>()}, size_of_the_encoding(value.content));
    } else if constexpr (tuple_in_order<T>) {
        std::uint64_t sum = size_of_the_head_of_a_tuple<T>;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((sum = saturating_add(sum, size_of_the_encoding(member<I>(value)))), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return sum;
    } else if constexpr (structure<T>) {
        std::uint64_t sum = size_of_the_fixed_part<T>();
        const auto add_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>)
                sum = saturating_add(sum, size_of_the_encoding(member<I>(value)));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (add_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return sum;
    } else if constexpr (is_an_optional<T>) {
        return value ? size_of_the_encoding(*value) : std::uint64_t{rfc8949::size_of_initial_byte};
    } else if constexpr (is_a_variant<T>) {
        std::uint64_t of_the_alternative = 0;
        const auto take_the_alternative = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if (value.index() == I)
                of_the_alternative = size_of_the_encoding(*std::get_if<I>(&value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (take_the_alternative(std::in_place_index<I>), ...);
        }(std::make_index_sequence<std::variant_size_v<T>>{});
        if constexpr (is_a_variant_selected_by_its_tags<T>)
            return of_the_alternative;
        else
            return saturating_add(std::uint64_t{size_of_the_heads_of_a_variant}, of_the_alternative);
    } else if constexpr (map_of_fixed_pairs<T>) {
        return saturating_add(std::uint64_t{size_of_an_offset},
                              saturating_mul(std::uint64_t{value.size()},
                                             std::uint64_t{encoded_size_of<typename T::key_type>() +
                                                           encoded_size_of<typename T::mapped_type>()}));
    } else if constexpr (map<T>) {
        const std::uint64_t heads_and_table =
            saturating_add(std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements},
                           saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
        return std::ranges::fold_left(value, heads_and_table, [](std::uint64_t sum, const auto &pair) {
            return saturating_add(sum, saturating_add(size_of_the_encoding(pair.first), size_of_the_encoding(pair.second)));
        });
    } else if constexpr (set_of_fixed_elements<T>) {
        return saturating_add(std::uint64_t{size_of_the_tag_head_of_a_set + size_of_an_offset},
                              saturating_mul(std::uint64_t{value.size()},
                                             std::uint64_t{encoded_size_of<typename T::key_type>()}));
    } else if constexpr (schema_set<T>) {
        const std::uint64_t heads_and_table =
            saturating_add(std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements + size_of_the_tag_head_of_a_set},
                           saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
        return std::ranges::fold_left(value, heads_and_table, [](std::uint64_t sum, const auto &element) {
            return saturating_add(sum, size_of_the_encoding(element));
        });
    } else if constexpr (typed_vector<T>) {
        return saturating_add(std::uint64_t{size_of_the_heads_of_a_typed_vector},
                              saturating_mul(std::uint64_t{value.size()}, std::uint64_t{sizeof(typename T::value_type)}));
    } else if constexpr (has_a_fixed_size<std::ranges::range_value_t<T>>) {
        return saturating_add(std::uint64_t{size_of_an_offset},
                            saturating_mul(std::uint64_t{value.size()},
                                                std::uint64_t{encoded_size_of<std::ranges::range_value_t<T>>()}));
    } else {
        const std::uint64_t heads_and_table =
            saturating_add(std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements},
                         saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
        return std::ranges::fold_left(value, heads_and_table, [](std::uint64_t sum, const auto &element) {
            return saturating_add(sum, size_of_the_encoding(element));
        });
    }
}

// The caller has checked that the size of the whole message is a uint32, so each count and each offset
// inside it is one too.
template <class S, class T> constexpr void put_schema(S &sink, const T &value)
{
    if constexpr (has_a_fixed_size<T>) {
        sink.put(encoded(value));
    } else if constexpr (string<T>) {
#if defined(WITH_UTF8CHECKS)
        if constexpr (is_a_checked_text_string<T>) {
            if (!is_valid_utf8(value)) [[unlikely]]
                sink.has_invalid_utf8 = true;
        }
#endif
        sink.put(head_in_native_width(major_type_of<T>, saturating_cast<std::uint32_t>(value.size())));
        sink.put(value);
    } else if constexpr (is_a_tagged_item<T>) {
        sink.put(head_in_shortest_form(major_type::tag, tag_number_of<T>()).used());
        put_schema(sink, value.content);
    } else if constexpr (tuple_in_order<T>) {
        sink.put(head_in_shortest_form(major_type::array, count_of_members<T>).used());
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (put_schema(sink, member<I>(value)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (structure<T>) {
        std::array<std::byte, size_of_the_fixed_part<T>()> fixed{};
        store<T, 0>(std::span{fixed}, value);
        std::uint64_t offset = size_of_the_fixed_part<T>();
        const auto store_the_entry = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>) {
                std::ranges::copy(
                    data_item_of(saturating_cast<std::uint32_t>(offset)),
                    std::span{fixed}.template subspan<offset_of_the_member<T, I>(), size_of_an_offset>().begin());
                offset = saturating_add(offset, size_of_the_encoding(member<I>(value)));
            }
        };
        const auto put_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>)
                put_schema(sink, member<I>(value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store_the_entry(std::in_place_index<I>), ...);
            sink.put(fixed);
            (put_the_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (is_an_optional<T>) {
        if (value)
            put_schema(sink, *value);
        else
            sink.put(data_item_of(nullptr));
    } else if constexpr (is_a_variant<T>) {
        if (value.valueless_by_exception()) [[unlikely]] {
            sink.has_a_variant_with_no_value = true;
            return;
        }
        if constexpr (!is_a_variant_selected_by_its_tags<T>) {
            sink.put(head_in_shortest_form(major_type::array, count_of_items_of_an_array_of_dynamic_elements).used());
            sink.put(data_item_of(saturating_cast<std::uint8_t>(value.index())));
        }
        const auto put_the_alternative = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if (value.index() == I)
                put_schema(sink, *std::get_if<I>(&value));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (put_the_alternative(std::in_place_index<I>), ...);
        }(std::make_index_sequence<std::variant_size_v<T>>{});
    } else if constexpr (map_of_fixed_pairs<T>) {
        sink.put(head_in_native_width(major_type::map, saturating_cast<std::uint32_t>(value.size())));
        for (const auto &pair : value) {
            sink.put(encoded(pair.first));
            sink.put(encoded(pair.second));
        }
    } else if constexpr (map<T>) {
        const std::uint32_t count = saturating_cast<std::uint32_t>(value.size());
        sink.put(head_in_shortest_form(major_type::array, count_of_items_of_an_array_of_dynamic_elements).used());
        sink.put(head_in_native_width(major_type::array, count));
        std::uint64_t offset =
            saturating_add(std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements},
                           saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
        for (const auto &pair : value) {
            sink.put(data_item_of(saturating_cast<std::uint32_t>(offset)));
            offset = saturating_add(offset, saturating_add(size_of_the_encoding(pair.first), size_of_the_encoding(pair.second)));
        }
        sink.put(head_in_native_width(major_type::map, count));
        for (const auto &pair : value) {
            put_schema(sink, pair.first);
            put_schema(sink, pair.second);
        }
    } else if constexpr (schema_set<T>) {
        const auto count = head_in_native_width(major_type::array, saturating_cast<std::uint32_t>(value.size()));
        if constexpr (set_of_fixed_elements<T>) {
            sink.put(head_in_shortest_form(major_type::tag, tag_of_a_set).used());
            sink.put(count);
            for (const auto &element : value)
                sink.put(encoded(element));
        } else {
            sink.put(head_in_shortest_form(major_type::array, count_of_items_of_an_array_of_dynamic_elements).used());
            sink.put(count);
            std::uint64_t offset = saturating_add(
                std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements + size_of_the_tag_head_of_a_set},
                saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
            for (const auto &element : value) {
                sink.put(data_item_of(saturating_cast<std::uint32_t>(offset)));
                offset = saturating_add(offset, size_of_the_encoding(element));
            }
            sink.put(head_in_shortest_form(major_type::tag, tag_of_a_set).used());
            sink.put(count);
            for (const auto &element : value)
                put_schema(sink, element);
        }
    } else if constexpr (typed_vector<T>) {
        using E = typename T::value_type;
        sink.put(tag_head_of_a_typed_array<E>);
        sink.put(head_in_native_width(
            major_type::byte_string,
            saturating_cast<std::uint32_t>(saturating_mul(std::uint64_t{value.size()}, std::uint64_t{sizeof(E)}))));
        put_the_elements(sink, std::span<const E>{value});
    } else {
        const auto count = head_in_native_width(major_type::array, saturating_cast<std::uint32_t>(value.size()));
        if constexpr (has_a_fixed_size<std::ranges::range_value_t<T>>) {
            sink.put(count);
            for (const auto &element : value)
                sink.put(encoded(element));
        } else {
            sink.put(head_in_shortest_form(major_type::array, count_of_items_of_an_array_of_dynamic_elements).used());
            sink.put(count);
            std::uint64_t offset =
                saturating_add(std::uint64_t{size_of_the_heads_of_an_array_of_dynamic_elements},
                             saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
            for (const auto &element : value) {
                sink.put(data_item_of(saturating_cast<std::uint32_t>(offset)));
                offset = saturating_add(offset, size_of_the_encoding(element));
            }
            sink.put(count);
            for (const auto &element : value)
                put_schema(sink, element);
        }
    }
}

// Gives a std::vector the size back that it had, when an encode into it ends with a throw.
template <class V> struct size_that_comes_back_after_a_throw {
    V &destination;
    std::size_t size;
    bool is_kept = false;
    constexpr ~size_that_comes_back_after_a_throw()
    {
        if (!is_kept) [[unlikely]]
            destination.resize(size);
    }
};

// The bytes of `item` from `offset` on. For an offset outside of `item` it gives no bytes, and the read that
// follows finds the end of the message.
template <byte B> constexpr std::span<const B> bytes_from(std::span<const B> item, std::uint64_t offset) noexcept
{
    front_and_rest<B> parts = split_at(start_at(item), offset);
    const std::size_t left = parts.rest.remaining();
    return split_at(std::move(parts.rest), left).front;
}

template <byte B> constexpr std::span<const B> bytes_left_at(cursor<B> at) noexcept
{
    const std::size_t left = at.remaining();
    return split_at(std::move(at), left).front;
}

// The cursor after the item of a T, with a check of its bounds and of nothing else. A path uses it to pass an
// item that stands before the one it reads. It reads no element of a container: the size of an item is fixed,
// or stands in its head, or follows from the last entry of its table.
template <class T, byte B> constexpr cursor<B> skip_schema(cursor<B> at) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return split_at(std::move(at), encoded_size_of<T>()).rest;
    } else if constexpr (is_a_tagged_item<T>) {
        return skip_schema<content_of_t<T>>(split_at(std::move(at), size_of_the_tag_head_of<T>()).rest);
    } else if constexpr (is_an_optional<T>) {
        const std::span<const B> item = bytes_left_at(std::move(at));
        front_and_rest<B> initial = split_at(start_at(item), rfc8949::size_of_initial_byte);
        if (!initial.rest) [[unlikely]]
            return {};
        if (to_uint8(initial.front.front()) == head_of<std::nullptr_t>())
            return std::move(initial.rest);
        return skip_schema<typename T::value_type>(start_at(item));
    } else if constexpr (is_a_variant_selected_by_its_tags<T>) {
        const std::span<const B> item = bytes_left_at(std::move(at));
        const std::size_t selected = [&]<class... Ts>(std::type_identity<std::variant<Ts...>>) {
            return alternative_of_the_tag_head<Ts...>(item);
        }(std::type_identity<T>{});
        cursor<B> next{};
        const auto pass_the_alternative = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if (selected == I)
                next = skip_schema<std::variant_alternative_t<I, T>>(start_at(item));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (pass_the_alternative(std::in_place_index<I>), ...);
        }(std::make_index_sequence<std::variant_size_v<T>>{});
        return next;
    } else if constexpr (is_a_variant<T>) {
        front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads_of_a_variant);
        if (!heads.rest) [[unlikely]]
            return {};
        const std::size_t index = argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(
            heads.front.template first<size_of_the_heads_of_a_variant>());
        cursor<B> next = std::move(heads.rest);
        bool is_an_alternative = false;
        const auto pass_the_alternative = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if (index == I) {
                next = skip_schema<std::variant_alternative_t<I, T>>(std::move(next));
                is_an_alternative = true;
            }
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (pass_the_alternative(std::in_place_index<I>), ...);
        }(std::make_index_sequence<std::variant_size_v<T>>{});
        if (!is_an_alternative) [[unlikely]]
            return {};
        return next;
    } else if constexpr (tuple_in_order<T>) {
        cursor<B> next = split_at(std::move(at), size_of_the_head_of_a_tuple<T>).rest;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((next = skip_schema<type_of_member<I, T>>(std::move(next))), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return next;
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        const std::span<const B> item = bytes_left_at(std::move(at));
        front_and_rest<B> fixed = split_at(start_at(item), size);
        if (!fixed.rest) [[unlikely]]
            return {};
        const std::span<const B, size> all = fixed.front.template first<size>();
        cursor<B> end = std::move(fixed.rest);
        const auto pass_the_last_dynamic_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            constexpr bool is_the_last = !has_a_fixed_size<type_of_member<I, T>> &&
                                         size_of_the_jump_table<T>(std::make_index_sequence<I + 1>{}) ==
                                             size_of_the_jump_table<T>(std::make_index_sequence<count_of_members<T>>{});
            if constexpr (is_the_last)
                end = skip_schema<type_of_member<I, T>>(start_at(
                    bytes_from(item, argument_after_the_head_at<std::uint32_t, offset_of_the_member<T, I>()>(all))));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (pass_the_last_dynamic_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return end;
    } else if constexpr (map_of_fixed_pairs<T> || set_of_fixed_elements<T> || string<T> || typed_vector<T> ||
                         (is_a_vector<T> && has_a_fixed_size<std::ranges::range_value_t<T>>)) {
        constexpr std::size_t place_of_the_count =
            typed_vector<T> ? size_of_the_tag_head_of_a_typed_array : (schema_set<T> ? size_of_the_tag_head_of_a_set : 0);
        constexpr std::size_t size_of_the_heads = place_of_the_count + size_of_an_offset;
        constexpr std::size_t size_of_one = [] {
            if constexpr (string<T> || typed_vector<T>)
                return std::size_t{1};
            else if constexpr (map<T>)
                return encoded_size_of<typename T::key_type>() + encoded_size_of<typename T::mapped_type>();
            else
                return encoded_size_of<std::ranges::range_value_t<T>>();
        }();
        front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads);
        if (!heads.rest) [[unlikely]]
            return {};
        const std::uint32_t count =
            argument_after_the_head_at<std::uint32_t, place_of_the_count>(heads.front.template first<size_of_the_heads>());
        return split_at(std::move(heads.rest), saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_one})).rest;
    } else {
        // A std::vector, a std::array or a map with a table of offsets: the last entry leads to the last
        // element, and the end of that element is the end of the item.
        const std::span<const B> item = bytes_left_at(std::move(at));
        front_and_rest<B> heads = split_at(start_at(item), size_before_the_table_of_an_array);
        if (!heads.rest) [[unlikely]]
            return {};
        const std::uint32_t count = argument_after_the_head_at<std::uint32_t, rfc8949::size_of_initial_byte>(
            heads.front.template first<size_before_the_table_of_an_array>());
        const std::uint64_t size_of_the_table = saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_an_offset});
        if (count == 0)
            return split_at(std::move(heads.rest),
                            size_of_an_offset + (schema_set<T> ? size_of_the_tag_head_of_a_set : 0))
                .rest;
        front_and_rest<B> last_entry = split_at(
            start_at(bytes_from(item, saturating_add(std::uint64_t{size_before_the_table_of_an_array},
                                                     size_of_the_table - size_of_an_offset))),
            size_of_an_offset);
        if (!last_entry.rest) [[unlikely]]
            return {};
        cursor<B> at_the_last = start_at(bytes_from(
            item, argument_after_the_head_at<std::uint32_t, 0>(last_entry.front.template first<size_of_an_offset>())));
        if constexpr (map<T>)
            return skip_schema<typename T::mapped_type>(skip_schema<typename T::key_type>(std::move(at_the_last)));
        else
            return skip_schema<std::ranges::range_value_t<T>>(std::move(at_the_last));
    }
}

template <class T> constexpr std::size_t index_of_the_member(std::string_view name) noexcept
{
    const std::array<std::string_view, count_of_members<T>> names = names_of_members<T>();
    return static_cast<std::size_t>(std::ranges::distance(names.begin(), std::ranges::find(names, name)));
}

// The place of an element from the start of its container: the size of the heads and the product of the
// count of elements before it and the size of one. The count of elements before it is less than a count of
// 32 bits, and both sizes are constants of less than 31 bits, so the sum has no overflow in 64 bits and
// needs no check at run time.
template <std::size_t SizeOfTheHeads, std::size_t SizeOfOne>
constexpr std::uint64_t place_of_the_element(std::uint64_t count_before) noexcept
{
    constexpr std::size_t greatest_size = std::size_t{1} << 31U;
    static_assert(SizeOfTheHeads < greatest_size && SizeOfOne < greatest_size);
    return std::uint64_t{SizeOfTheHeads} + count_before * std::uint64_t{SizeOfOne};
}

template <class Named, class V>
concept is_read_as =
    std::same_as<Named, V> ||
    (text_string<Named> && text_string<V> && !is_a_checked_text_string<Named> && !is_a_checked_text_string<V>) ||
    (byte_string<Named> && byte_string<V>);

// The type of the item that the segments of Path from segment K on name in a Current. A std::optional on the
// way is passed, as the read passes it.
template <class Current, path_expression Path, std::size_t K> struct type_at_the_schema_path {
};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && !is_an_optional<Current>)
struct type_at_the_schema_path<Current, Path, K> : std::type_identity<Current> {
};
template <class Current, path_expression Path, std::size_t K>
    requires is_an_optional<Current>
struct type_at_the_schema_path<Current, Path, K> : type_at_the_schema_path<typename Current::value_type, Path, K> {
};
template <structure Current, path_expression Path, std::size_t K>
    requires(K < Path.count && Path.segments[K].is_a_name &&
             index_of_the_member<Current>(Path.view().substr(Path.segments[K].start_of_the_name,
                                                             Path.segments[K].size_of_the_name)) <
                 count_of_members<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<
          type_of_member<index_of_the_member<Current>(Path.view().substr(Path.segments[K].start_of_the_name,
                                                                         Path.segments[K].size_of_the_name)),
                         Current>,
          Path, K + 1> {
};
template <class Current, path_expression Path, std::size_t K>
    requires(K < Path.count && !Path.segments[K].is_a_name && (is_a_vector<Current> || is_a_std_array<Current>) &&
             !byte_string<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<std::ranges::range_value_t<Current>, Path, K + 1> {
};

// As what a walk gives an item of the type L to the function of the user: a text and a byte string as a view
// of the bytes, every other type as itself. A std::u8string stays itself, because its read checks UTF-8.
template <class L> struct given_by_a_walk : std::type_identity<L> {
};
template <text_string L>
    requires(!is_a_checked_text_string<L>)
struct given_by_a_walk<L> : std::type_identity<std::string_view> {
};
template <byte_string L> struct given_by_a_walk<L> : std::type_identity<std::span<const std::byte>> {
};

// The value of a path with a selector: the function of the user, the one object that is filled for each item,
// and the place of the first array that a selector stands on.
template <class F, class Leaf> struct walk_of_a_schema {
    F &each;
    Leaf leaf{};
    std::size_t place_of_the_first_array = 0;
    bool an_array_was_entered = false;
};
template <class V> inline constexpr bool is_a_walk_of_a_schema = false;
template <class F, class Leaf> inline constexpr bool is_a_walk_of_a_schema<walk_of_a_schema<F, Leaf>> = true;

template <path_expression Path, std::size_t K> constexpr bool a_selector_stands_behind_segment() noexcept
{
    return std::ranges::any_of(Path.steps().subspan(K + 1), &segment::is_a_slice);
}

// Follows the segments of Path from segment K on. `item` starts at the item of the type Current and ends
// where the message ends. A name becomes a member at compile time. Each dynamic member and each element of
// dynamic size on the way costs one load from a jump table.
template <bool types_are_checked, bool goes_forward_only, path_expression Path, std::size_t K, class Current, byte B,
          class V, class Arguments>
CBOR_FLATTEN constexpr decode_result read_at_the_schema_path(std::span<const B> item, std::span<const B> encoded,
                                                             const Arguments &arguments, V &value)
{
    static_assert(goes_forward_only == Path.selects_several_items());
    const std::size_t place = encoded.size() - item.size();
    const auto failed = [&](errc ec, std::size_t at) {
        if constexpr (!is_a_walk_of_a_schema<V>)
            value = V{};
        return decode_result{at, ec};
    };
    if constexpr (K == Path.count && !(is_an_optional<Current> && !is_an_optional<V>)) {
        static_assert(is_read_as<Current, V>, "cbor: the value has the type of the member that the path names");
        report_of_the_error report;
        const cursor<B> end = read_schema<types_are_checked>(start_at(item), value, encoded, report);
        if (!end) [[unlikely]]
            return failed(report.found.ec, report.found.offset);
        if constexpr (goes_forward_only)
            return {encoded.size() - end.remaining(), errc{}};
        else
            return {place, errc{}};
    } else if constexpr (is_an_optional<Current>) {
        front_and_rest<B> initial = split_at(start_at(item), rfc8949::size_of_initial_byte);
        if (!initial.rest) [[unlikely]]
            return failed(errc::unexpected_end, encoded.size());
        if (to_uint8(initial.front.front()) == head_of<std::nullptr_t>()) [[unlikely]]
            return failed(errc::path_not_found, place);
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K, typename Current::value_type>(item, encoded, arguments, value);
    } else if constexpr (is_a_pair_or_a_tuple<Current>) {
        static_assert(!Path.segments[K].is_a_name,
                      "cbor: an index of the path selects an element of a std::pair or of a std::tuple");
        static_assert(!Path.segments[K].takes_an_argument && !Path.segments[K].is_a_slice,
                      "cbor: the index of an element of a std::pair or of a std::tuple is written in the path, "
                      "because the type of the element follows from it");
        constexpr std::size_t count_of_the_elements = count_of_members<Current>;
        constexpr std::size_t I =
            static_cast<std::size_t>(count_of_elements_before(Path.segments[K].index, count_of_the_elements));
        static_assert(I < count_of_the_elements,
                      "cbor: the std::pair or the std::tuple has no element at the index of the path");
        constexpr std::size_t size_of_the_head = size_of_the_head_of_a_tuple<Current>;
        front_and_rest<B> head = split_at(start_at(item), size_of_the_head);
        if (!head.rest) [[unlikely]]
            return failed(errc::unexpected_end, encoded.size());
        if constexpr (types_are_checked) {
            const heads_are_compared<B, size_of_the_head> heads{head.front.template first<size_of_the_head>()};
            if (!heads(array_of<count_of_the_elements>{}, place_at<0>{})) [[unlikely]]
                return failed(errc::incorrect_type, place);
        }
        cursor<B> next = std::move(head.rest);
        [&]<std::size_t... J>(std::index_sequence<J...>) {
            ((next = skip_schema<type_of_member<J, Current>>(std::move(next))), ...);
        }(std::make_index_sequence<I>{});
        if (!next) [[unlikely]]
            return failed(errc::unexpected_end, encoded.size());
        const std::size_t left = next.remaining();
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, type_of_member<I, Current>>(
            split_at(std::move(next), left).front, encoded, arguments, value);
    } else if constexpr (Path.segments[K].is_a_name) {
        static_assert(structure<Current>, "cbor: a name of the path selects a member of a struct");
        constexpr std::size_t I = index_of_the_member<Current>(
            Path.view().substr(Path.segments[K].start_of_the_name, Path.segments[K].size_of_the_name));
        static_assert(I < count_of_members<Current>, "cbor: the struct has no member with the name of the path");
        using M = type_of_member<I, Current>;
        constexpr std::size_t size = size_of_the_fixed_part<Current>();
        constexpr std::size_t offset = offset_of_the_member<Current, I>();
        front_and_rest<B> fixed = split_at(start_at(item), size);
        if (!fixed.rest) [[unlikely]]
            return failed(errc::unexpected_end, encoded.size());
        const std::span<const B, size> all = fixed.front.template first<size>();
        if constexpr (types_are_checked) {
            const heads_are_compared<B, size> heads{all};
            if constexpr (struct_with_a_tag<Current>) {
                if (!heads(tag_head_with<tag_number_of<Current>()>{}, place_at<0>{})) [[unlikely]]
                    return failed(errc::incorrect_type, place);
            }
            if (!heads(array_of<count_of_items_of_the_struct<Current>()>{}, place_at<size_of_the_tag_head_of<Current>()>{}))
                [[unlikely]]
                return failed(errc::incorrect_type, place);
        }
        if constexpr (has_a_fixed_size<M>) {
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(bytes_from(item, offset), encoded, arguments, value);
        } else {
            if constexpr (types_are_checked) {
                if (byte_at<offset>(all) != head_of<std::uint32_t>()) [[unlikely]]
                    return failed(errc::incorrect_type, place + offset);
            }
            const std::uint64_t start_of_the_member = argument_after_the_head_at<std::uint32_t, offset>(all);
            if constexpr (goes_forward_only) {
                if (start_of_the_member < size) [[unlikely]]
                    return failed(errc::incorrect_type, place + offset);
            }
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(
                bytes_from(item, start_of_the_member), encoded, arguments, value);
        }
    } else {
        static_assert((is_a_vector<Current> || is_a_std_array<Current>) && !byte_string<Current>,
                      "cbor: an index or a selector of the path selects from a std::vector or a std::array");
        using E = std::ranges::range_value_t<Current>;
        constexpr bool takes_an_argument = Path.segments[K].takes_an_argument;
        constexpr bool is_a_slice = Path.segments[K].is_a_slice;
        // The count of elements before the one that the index names, or `count` where it names none. The
        // type of an argument is known here, so an index of an unsigned type costs one compare.
        const auto count_before_the_index = [&](std::uint64_t count) -> std::uint64_t {
            if constexpr (takes_an_argument)
                return count_of_elements_before_an_argument(std::get<Path.count_of_arguments_before(K)>(arguments), count);
            else
                return count_of_elements_before(Path.segments[K].index, count);
        };
        // The heads of the container were read, and it holds `count` elements. For an index: reads the one
        // element that it names. For a selector: calls the function of the user for each element that it
        // selects, in the order of the bytes. `read_the_element` reads the element with a given count of
        // elements before it into a given value. `end_of_the_reads` is the place behind the last byte that
        // was read, which a selector moves forward with each element.
        const auto read_what_the_segment_selects = [&](std::uint64_t count, std::size_t &end_of_the_reads,
                                                       const auto &read_the_element) -> decode_result {
            if constexpr (!is_a_slice) {
                const std::uint64_t before = count_before_the_index(count);
                if (before == count) [[unlikely]]
                    return failed(errc::path_not_found, place);
                return read_the_element(before, value);
            } else {
                static_assert(is_a_walk_of_a_schema<V>, "cbor: the value of a path with a selector is a function");
                if (!value.an_array_was_entered) {
                    value.an_array_was_entered = true;
                    value.place_of_the_first_array = place;
                }
                const std::uint64_t lower = bound_of_a_slice(Path.segments[K].index, count);
                const std::uint64_t upper =
                    Path.segments[K].has_an_end ? bound_of_a_slice(Path.segments[K].end, count) : count;
                const std::uint64_t step = static_cast<std::uint64_t>(Path.segments[K].step);
                if (step == 0 || lower >= upper)
                    return {end_of_the_reads, errc{}};
                for (std::uint64_t before = lower;; before += step) {
                    decode_result of_the_element{0, errc{}};
                    if constexpr (a_selector_stands_behind_segment<Path, K>()) {
                        of_the_element = read_the_element(before, value);
                    } else {
                        of_the_element = read_the_element(before, value.leaf);
                        if (of_the_element.ec == errc{}) [[likely]]
                            value.each(std::as_const(value.leaf));
                    }
                    // An element that does not hold the item selects nothing (RFC 9535, section 2.1.2).
                    if (of_the_element.ec == errc{}) [[likely]]
                        end_of_the_reads = of_the_element.offset;
                    else if (of_the_element.ec != errc::path_not_found)
                        return of_the_element;
                    if (upper - before <= step)
                        return {end_of_the_reads, errc{}};
                }
            }
        };
        if constexpr (typed_array_element<E>) {
            static_assert(K + 1 == Path.count, "cbor: an element of a container of numbers is the end of a path");
            static_assert(is_a_slice || std::same_as<E, V>,
                          "cbor: the value has the type of the element that the path names");
            // `elements` starts at the first element and ends where the message ends.
            const auto read_the_number_in = [&](std::span<const B> elements) {
                return [&, elements](std::uint64_t before, E &number) -> decode_result {
                    const std::span<const B> at_the_index =
                        bytes_from(elements, place_of_the_element<0, sizeof(E)>(before));
                    front_and_rest<B> of_the_element = split_at(start_at(at_the_index), sizeof(E));
                    if (!of_the_element.rest) [[unlikely]]
                        return failed(errc::unexpected_end, encoded.size());
                    number = from_little_endian<E>(of_the_element.front.template first<sizeof(E)>());
                    if constexpr (goes_forward_only)
                        return {encoded.size() - of_the_element.rest.remaining(), errc{}};
                    else
                        return {encoded.size() - at_the_index.size(), errc{}};
                };
            };
            if constexpr (is_a_std_array<Current>) {
                constexpr std::size_t count_of_the_array = std::tuple_size_v<Current>;
                static_assert(std::in_range<std::uint32_t>(count_of_the_array));
                constexpr std::uint64_t written_index =
                    takes_an_argument || is_a_slice ? 0 : count_of_elements_before(Path.segments[K].index, count_of_the_array);
                static_assert(takes_an_argument || is_a_slice || written_index < count_of_the_array,
                              "cbor: the std::array has no element at the index of the path");
                constexpr std::size_t size_of_the_array = encoded_size_of<Current>();
                front_and_rest<B> whole = split_at(start_at(item), size_of_the_array);
                if (!whole.rest) [[unlikely]]
                    return failed(errc::unexpected_end, encoded.size());
                const std::span<const B, size_of_the_array> all = whole.front.template first<size_of_the_array>();
                if constexpr (types_are_checked) {
                    const heads_are_compared<B, size_of_the_array> heads{all};
                    if (!heads(typed_array_of<E, count_of_the_array>{}, place_at<0>{})) [[unlikely]]
                        return failed(errc::incorrect_type, place);
                }
                std::size_t end_of_the_reads = place + size_of_the_heads_of_a_typed_std_array<Current>;
                return read_what_the_segment_selects(
                    count_of_the_array, end_of_the_reads,
                    read_the_number_in(bytes_from(item, size_of_the_heads_of_a_typed_std_array<Current>)));
            } else {
                front_and_rest<B> before_the_elements = split_at(start_at(item), size_of_the_heads_of_a_typed_vector);
                if (!before_the_elements.rest) [[unlikely]]
                    return failed(errc::unexpected_end, encoded.size());
                const std::span<const B, size_of_the_heads_of_a_typed_vector> heads =
                    before_the_elements.front.template first<size_of_the_heads_of_a_typed_vector>();
                if constexpr (types_are_checked) {
                    const bool is_a_typed_array =
                        std::ranges::equal(tag_head_of_a_typed_array<E>,
                                           part<0, size_of_the_tag_head_of_a_typed_array>(heads),
                                           [](std::byte e, B found) {
                                               return std::to_integer<std::uint8_t>(e) == to_uint8(found);
                                           }) &&
                        byte_at<size_of_the_tag_head_of_a_typed_array>(heads) ==
                            initial_byte_before_a_count_of_four_bytes<major_type::byte_string>;
                    if (!is_a_typed_array) [[unlikely]]
                        return failed(errc::incorrect_type, place);
                }
                const std::uint64_t count =
                    argument_after_the_head_at<std::uint32_t, size_of_the_tag_head_of_a_typed_array>(heads) >>
                    shift_of_a_typed_array<E>;
                std::size_t end_of_the_reads = place + size_of_the_heads_of_a_typed_vector;
                return read_what_the_segment_selects(count, end_of_the_reads,
                                                     read_the_number_in(bytes_left_at(std::move(before_the_elements.rest))));
            }
        } else if constexpr (has_a_fixed_size<Current>) {
            constexpr std::size_t count_of_the_array = std::tuple_size_v<Current>;
            static_assert(std::in_range<std::uint32_t>(count_of_the_array));
            constexpr std::uint64_t written_index =
                takes_an_argument || is_a_slice ? 0 : count_of_elements_before(Path.segments[K].index, count_of_the_array);
            static_assert(takes_an_argument || is_a_slice || written_index < count_of_the_array,
                          "cbor: the std::array has no element at the index of the path");
            constexpr std::size_t size_of_the_array = encoded_size_of<Current>();
            constexpr std::size_t size_of_the_head = size_of_the_array - count_of_the_array * encoded_size_of<E>();
            front_and_rest<B> whole = split_at(start_at(item), size_of_the_array);
            if (!whole.rest) [[unlikely]]
                return failed(errc::unexpected_end, encoded.size());
            if constexpr (types_are_checked) {
                const heads_are_compared<B, size_of_the_array> heads{whole.front.template first<size_of_the_array>()};
                if (!heads(array_of<count_of_the_array>{}, place_at<0>{})) [[unlikely]]
                    return failed(errc::incorrect_type, place);
            }
            std::size_t end_of_the_reads = place + size_of_the_head;
            return read_what_the_segment_selects(
                count_of_the_array, end_of_the_reads, [&](std::uint64_t before, auto &into) -> decode_result {
                    return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                        bytes_from(item, place_of_the_element<size_of_the_head, encoded_size_of<E>()>(before)), encoded,
                        arguments, into);
                });
        } else {
            constexpr bool elements_are_fixed = has_a_fixed_size<E>;
            constexpr std::size_t size_of_the_heads = elements_are_fixed ? size_of_an_offset : size_before_the_table_of_an_array;
            constexpr std::size_t place_of_the_count = size_of_the_heads - size_of_an_offset;
            front_and_rest<B> before_the_elements = split_at(start_at(item), size_of_the_heads);
            if (!before_the_elements.rest) [[unlikely]]
                return failed(errc::unexpected_end, encoded.size());
            const std::span<const B, size_of_the_heads> heads = before_the_elements.front.template first<size_of_the_heads>();
            if constexpr (types_are_checked) {
                const bool has_the_first_head =
                    elements_are_fixed || byte_at<0>(heads) == initial_byte_of_an_array_of_dynamic_elements;
                if (!has_the_first_head ||
                    byte_at<place_of_the_count>(heads) != initial_byte_before_a_count_of_four_bytes<major_type::array>)
                    [[unlikely]]
                    return failed(errc::incorrect_type, place);
            }
            const std::uint64_t count = argument_after_the_head_at<std::uint32_t, place_of_the_count>(heads);
            constexpr std::size_t size_of_one = elements_are_fixed ? size_among_the_fixed_members<E>() : size_of_an_offset;
            // Behind the heads, and for elements of dynamic size also behind the table and the second count:
            // the first place at which an element of dynamic size may start. The count has 32 bits and the
            // sizes are constants, so the sum has no overflow in 64 bits.
            const std::uint64_t size_before_the_first_element =
                elements_are_fixed ? std::uint64_t{size_of_the_heads}
                                   : place_of_the_element<size_of_the_heads_of_an_array_of_dynamic_elements,
                                                          size_of_an_offset>(count);
            std::size_t end_of_the_reads = place + saturating_cast<std::size_t>(size_before_the_first_element);
            return read_what_the_segment_selects(
                count, end_of_the_reads, [&](std::uint64_t before, auto &into) -> decode_result {
                    const std::span<const B> at_the_index =
                        bytes_from(item, place_of_the_element<size_of_the_heads, size_of_one>(before));
                    if constexpr (elements_are_fixed) {
                        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                            at_the_index, encoded, arguments, into);
                    } else {
                        front_and_rest<B> of_the_entry = split_at(start_at(at_the_index), size_of_an_offset);
                        if (!of_the_entry.rest) [[unlikely]]
                            return failed(errc::unexpected_end, encoded.size());
                        const std::span<const B, size_of_an_offset> entry =
                            of_the_entry.front.template first<size_of_an_offset>();
                        if constexpr (types_are_checked) {
                            if (byte_at<0>(entry) != head_of<std::uint32_t>()) [[unlikely]]
                                return failed(errc::incorrect_type, encoded.size() - at_the_index.size());
                        }
                        const std::uint64_t start_of_the_element = argument_after_the_head_at<std::uint32_t, 0>(entry);
                        if constexpr (goes_forward_only) {
                            // The walk goes forward only: an element starts at or behind the end of the
                            // last read.
                            if (start_of_the_element < end_of_the_reads - place) [[unlikely]]
                                return failed(errc::incorrect_type, encoded.size() - at_the_index.size());
                        }
                        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                            bytes_from(item, start_of_the_element), encoded, arguments, into);
                    }
                });
        }
    }
}

// The item of fixed place that a path names in a type of fixed size: its type, and its place from the first
// byte of the encoding. A name selects a member of a struct; a written index selects an element of a
// std::array of items. A path that names no such item has no `type` here.
template <class Current, path_expression Path, std::size_t K> struct item_at_the_path {
};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && has_a_fixed_size<Current>)
struct item_at_the_path<Current, Path, K> : std::type_identity<Current> {
    static constexpr std::size_t place = 0;
};
template <class Current, path_expression Path, std::size_t K>
inline constexpr std::size_t index_of_the_member_at_the_segment =
    index_of_the_member<Current>(Path.view().substr(Path.segments[K].start_of_the_name, Path.segments[K].size_of_the_name));
template <structure Current, path_expression Path, std::size_t K>
    requires(K < Path.count && Path.segments[K].is_a_name &&
             index_of_the_member_at_the_segment<Current, Path, K> < count_of_members<Current> &&
             has_a_fixed_size<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>> && requires {
                 typename item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>,
                                           Path, K + 1>::type;
             })
struct item_at_the_path<Current, Path, K>
    : item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path, K + 1> {
    static constexpr std::size_t place =
        offset_of_the_member<Current, index_of_the_member_at_the_segment<Current, Path, K>>() +
        item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path, K + 1>::place;
};
template <class E, std::size_t N, path_expression Path, std::size_t K>
    requires(K < Path.count && !Path.segments[K].is_a_name && !Path.segments[K].takes_an_argument &&
             !Path.segments[K].is_a_slice &&
             !typed_std_array<std::array<E, N>> && count_of_elements_before(Path.segments[K].index, N) < N &&
             requires { typename item_at_the_path<E, Path, K + 1>::type; })
struct item_at_the_path<std::array<E, N>, Path, K> : item_at_the_path<E, Path, K + 1> {
    static constexpr std::size_t place =
        offset_of_the_element<std::array<E, N>,
                              static_cast<std::size_t>(count_of_elements_before(Path.segments[K].index, N))>() +
        item_at_the_path<E, Path, K + 1>::place;
};

template <class T, auto Path>
concept names_an_item_of_fixed_place = requires { typename item_at_the_path<T, Path, 0>::type; };

// Gives to `give` the heads that the checked read of the path compares: of each struct and std::array on the
// way, and every head of the item that the path names. `At` is the place of the Current. It stops at the first
// call that gives false.
template <class Current, path_expression Path, std::size_t K, std::size_t At, class Give>
constexpr bool visit_the_heads_on_the_way(Give &give) noexcept
{
    if constexpr (K == Path.count) {
        return visit_the_layout<Current, At>(give);
    } else if constexpr (structure<Current>) {
        constexpr std::size_t I = index_of_the_member_at_the_segment<Current, Path, K>;
        if constexpr (struct_with_a_tag<Current>) {
            if (!give(tag_head_with<tag_number_of<Current>()>{}, place_at<At>{}))
                return false;
        }
        if (!give(array_of<count_of_items_of_the_struct<Current>()>{}, place_at<At + size_of_the_tag_head_of<Current>()>{}))
            return false;
        return visit_the_heads_on_the_way<type_of_member<I, Current>, Path, K + 1,
                                          At + offset_of_the_member<Current, I>()>(give);
    } else {
        constexpr std::size_t count = std::tuple_size_v<Current>;
        constexpr std::size_t I = static_cast<std::size_t>(count_of_elements_before(Path.segments[K].index, count));
        if (!give(array_of<count>{}, place_at<At>{}))
            return false;
        return visit_the_heads_on_the_way<typename Current::value_type, Path, K + 1,
                                          At + offset_of_the_element<Current, I>()>(give);
    }
}

template <class T, path_expression Path, std::size_t N>
constexpr typename item_at_the_path<T, Path, 0>::type load_the_item_at_the_path(std::span<const std::byte, N> all) noexcept
{
    using item = item_at_the_path<T, Path, 0>;
    typename item::type loaded{};
    load<typename item::type, item::place>(all, loaded);
    return loaded;
}

}

namespace schema
{

/// An object whose bytes are the CBOR data item of a `T` of fixed size, as `cbor::schema::encode` writes it.
/// The write of the object is a copy of its bytes, and the read is one compare of the heads and a copy. A
/// member is loaded from its place when the program asks for it: `archived.get<"$.engine.cc">()`. The object
/// always holds the valid encoding of a `T`.
template <detail::schema_struct_of_fixed_size T> class archived
{
    static constexpr std::size_t size = detail::encoded_size_of<T>();
    std::array<std::byte, size> bytes;

    template <range_of_bytes R, detail::schema_struct_of_fixed_size U>
    friend constexpr decode_result decode(const R &encoded, archived<U> &destination) noexcept;

  public:
    /// Holds the encoding of `from`. It throws `std::invalid_argument` for a `std::chrono::year_month_day` in
    /// `from` that is no date of the calendar.
    constexpr explicit archived(const T &from) : bytes{detail::encoded(from)} {}

    /// The member that `path` names, loaded from its place. A name selects a member of a struct, and an index
    /// selects an element of a `std::array`. A path that names no such member does not compile.
    template <path_expression path>
        requires detail::names_an_item_of_fixed_place<T, path>
    CBOR_FLATTEN constexpr typename detail::item_at_the_path<T, path, 0>::type get() const noexcept
    {
        return detail::load_the_item_at_the_path<T, path>(std::span<const std::byte, size>{bytes});
    }

    /// Stores `member` at the place of the member that `path` names. A `member` of another type than that
    /// member does not compile. It throws `std::invalid_argument` for a `std::chrono::year_month_day` that is
    /// no date of the calendar, and the object then holds what it held before.
    template <path_expression path, class V>
        requires detail::names_an_item_of_fixed_place<T, path> &&
                 std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
    constexpr void set(const V &member)
    {
        constexpr std::size_t place = detail::item_at_the_path<T, path, 0>::place;
        const std::array<std::byte, detail::encoded_size_of<V>()> encoded_member = detail::encoded(member);
        std::ranges::copy(encoded_member,
                          std::span<std::byte, size>{bytes}.template subspan<place, detail::encoded_size_of<V>()>().begin());
    }

    /// Every member, loaded into a `T`.
    CBOR_FLATTEN constexpr T value() const noexcept
    {
        T loaded{};
        detail::load<T, 0>(std::span<const std::byte, size>{bytes}, loaded);
        return loaded;
    }

    /// The bytes of the object: one CBOR data item.
    constexpr std::span<const std::byte, size> as_bytes() const noexcept
    {
        static_assert(sizeof(archived) == size && std::is_trivially_copyable_v<archived>);
        return std::span<const std::byte, size>{bytes};
    }
};

template <detail::schema_struct_of_fixed_size T> class archived_view;
}

namespace detail
{
template <class T>
constexpr std::expected<schema::archived_view<T>, decode_result>
view_the_item_at_the_start(std::span<const std::byte> all_bytes) noexcept;
}

namespace schema
{

/// A view of the bytes of one CBOR data item of a `T` of fixed size, where they stand: it owns nothing and
/// copies nothing. A member is loaded from its place when the program asks for it:
/// `view.get<"$.engine.cc">()`. `cbor::schema::access` makes it from checked bytes, and a
/// `cbor::schema::archived` converts to it. The bytes must live and stay unchanged as long as the view is used.
template <detail::schema_struct_of_fixed_size T> class archived_view
{
    static constexpr std::size_t size = detail::encoded_size_of<T>();
    std::span<const std::byte, size> bytes;

    constexpr explicit archived_view(std::span<const std::byte, size> checked) noexcept : bytes{checked} {}
    template <class U>
    friend constexpr std::expected<archived_view<U>, decode_result>
    detail::view_the_item_at_the_start(std::span<const std::byte> all_bytes) noexcept;

  public:
    constexpr archived_view(const archived<T> &from CBOR_LIFETIMEBOUND) noexcept : bytes{from.as_bytes()} {}
    archived_view(const archived<T> &&) = delete;

    /// The member that `path` names, loaded from its place. A name selects a member of a struct, and an index
    /// selects an element of a `std::array`. A path that names no such member does not compile.
    template <path_expression path>
        requires detail::names_an_item_of_fixed_place<T, path>
    CBOR_FLATTEN constexpr typename detail::item_at_the_path<T, path, 0>::type get() const noexcept
    {
        return detail::load_the_item_at_the_path<T, path>(bytes);
    }

    /// Every member, loaded into a `T`.
    CBOR_FLATTEN constexpr T value() const noexcept
    {
        T loaded{};
        detail::load<T, 0>(bytes, loaded);
        return loaded;
    }

    /// The bytes that the view points at: one CBOR data item.
    constexpr std::span<const std::byte, size> as_bytes() const noexcept { return bytes; }
};

/// Writes `value` to the start of `destination` as one data item of a fixed size. It throws
/// `std::invalid_argument` for a `std::chrono::year_month_day` that is no date of the calendar.
template <byte B, std::size_t N, detail::schema_struct_of_fixed_size T>
constexpr encode_result encode(std::span<B, N> destination, const T &value)
{
    detail::fixed_sink<B> sink{destination};
    sink.put(detail::encoded(value));
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::output_too_small};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item of a fixed size. It throws `std::invalid_argument` for a
/// `std::chrono::year_month_day` that is no date of the calendar; `destination` then holds what it held before.
template <byte B, class A, detail::schema_struct_of_fixed_size T>
constexpr void encode(std::vector<B, A> &destination, const T &value)
{
    detail::growing_sink<B, A> sink{destination};
    sink.put(detail::encoded(value));
}

/// Writes `value`, which has a member of dynamic size, to the start of `destination` as one data item. It
/// throws `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and
/// `std::invalid_argument` for a `std::u8string` whose content is not UTF-8 and for a `std::variant` that
/// holds no value.
template <byte B, std::size_t N, detail::schema_struct_of_dynamic_size T>
constexpr encode_result encode(std::span<B, N> destination, const T &value)
{
    if (!std::in_range<std::uint32_t>(detail::size_of_the_encoding(value))) [[unlikely]]
        detail::throw_length_error(detail::message_is_too_large);
    detail::fixed_sink<B> sink{destination};
    detail::put_schema(sink, value);
    if (sink.has_invalid_utf8) [[unlikely]]
        detail::throw_invalid_argument(detail::text_is_not_utf8);
    if (sink.has_a_variant_with_no_value) [[unlikely]]
        detail::throw_invalid_argument(detail::variant_holds_no_value);
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::output_too_small};
    return {sink.size, errc{}};
}

/// Appends `value`, which has a member of dynamic size, to `destination` as one data item. It throws
/// `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and `std::invalid_argument`
/// for a `std::u8string` whose content is not UTF-8 and for a `std::variant` that holds no value;
/// `destination` then holds what it held before.
template <byte B, class A, detail::schema_struct_of_dynamic_size T>
constexpr void encode(std::vector<B, A> &destination, const T &value)
{
    if (!std::in_range<std::uint32_t>(detail::size_of_the_encoding(value))) [[unlikely]]
        detail::throw_length_error(detail::message_is_too_large);
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination, destination.size()};
    detail::growing_sink<B, A> sink{destination};
    detail::put_schema(sink, value);
    if (sink.has_invalid_utf8) [[unlikely]]
        detail::throw_invalid_argument(detail::text_is_not_utf8);
    if (sink.has_a_variant_with_no_value) [[unlikely]]
        detail::throw_invalid_argument(detail::variant_holds_no_value);
    guard.is_kept = true;
}

/// Reads the data item at the start of `encoded` into `value`, and checks that each member has the type that
/// `T` states. `encoded` may be longer than the item. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr decode_result decode(const R &encoded, T &value) noexcept
{
    using B = std::ranges::range_value_t<R>;
    constexpr std::size_t size = detail::encoded_size_of<T>();
    const std::span<const B> bytes = detail::bytes_of(encoded);
    detail::front_and_rest<B> item = detail::split_at(detail::start_at(bytes), size);
    if (!item.rest) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    const std::span<const B, size> all = item.front.template first<size>();
    if (!detail::the_layout_is_the_one_of<T>(all)) [[unlikely]] {
        value = T{};
        return detail::find_the_error_of_the_layout<T>(all);
    }
    detail::load<T, 0>(all, value);
    return {size, errc{}};
}

/// Reads the data item at the start of `encoded` into `value` for a peer that the program trusts. It checks
/// only that the item lies inside `encoded`. It does not check a type: where a head is not the one that `T`
/// states, the member gets some value of its type. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr decode_result unverified_decode(const R &encoded, T &value) noexcept
{
    using B = std::ranges::range_value_t<R>;
    constexpr std::size_t size = detail::encoded_size_of<T>();
    const std::span<const B> bytes = detail::bytes_of(encoded);
    detail::front_and_rest<B> item = detail::split_at(detail::start_at(bytes), size);
    if (!item.rest) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    detail::load<T, 0>(item.front.template first<size>(), value);
    return {size, errc{}};
}

/// Reads a `T` that has a text or a `std::vector` in it, and checks each type, each length and each count.
/// The members stand in the order of `T`; a message that keeps another order is refused. The bytes of a text
/// are not checked to be UTF-8. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr decode_result decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr decode_result decode(R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr decode_result decode(R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// Reads a `T` that has a text or a `std::vector` in it for a peer that the program trusts. It checks that
/// each length and each count lies inside `encoded` and that the members stand in the order of `T`. It does
/// not check a type, and it does not check that a `std::u8string` is UTF-8. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr decode_result unverified_decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// The same read into a `value` that then points into `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr decode_result unverified_decode(R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr decode_result unverified_decode(R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// Reads the one member that `path` names in a `T` at the start of `encoded` into `value`, with no read of
/// the other members: `cbor::schema::at_path<lot, "$.cars[500].engine.cc">(encoded, cc)`. A name that `T`
/// does not have does not compile. An index is checked against the count of its array. A pair of braces in
/// the place of an index, as in `"$.cars[{}].engine.cc"`, takes the index from `indices`, one for each pair
/// in the order of the path; a negative index counts from the end, and a count of indices that is not the
/// count of pairs does not compile. It checks the type
/// of each item that it reads. After an error, `value` holds `V{}`. After a success, the offset of the
/// result is the place of the member.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result at_path(const R &encoded, V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read into a `value` that then points into `encoded`.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result at_path(R &encoded CBOR_CAPTURED_BY(value), V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result at_path(R encoded CBOR_CAPTURED_BY(value), V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The read of one member for a peer that the program trusts. It checks that each place lies inside
/// `encoded` and each index against the count of its array; it does not check a type or that a
/// `std::u8string` is UTF-8.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result unverified_at_path(const R &encoded, V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read into a `value` that then points into `encoded`.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result unverified_at_path(R &encoded CBOR_CAPTURED_BY(value), V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class V, detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr decode_result unverified_at_path(R encoded CBOR_CAPTURED_BY(value), V &value, Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(bytes, bytes, std::tuple<Indices...>{indices...}, value);
}


}

namespace detail
{
template <class T, path_expression Path>
using leaf_of_the_walk = typename given_by_a_walk<typename type_at_the_schema_path<T, Path, 0>::type>::type;

template <class T, auto Path, class F>
concept takes_each_item_of_the_walk =
    Path.selects_several_items() && requires { typename leaf_of_the_walk<T, Path>; } &&
    std::invocable<F &, const leaf_of_the_walk<T, Path> &>;

template <bool types_are_checked, class T, path_expression Path, byte B, class F, class Arguments>
constexpr decode_result call_for_each_item_at_the_schema_path(std::span<const B> bytes, F &each,
                                                              const Arguments &arguments)
{
    walk_of_a_schema<F, leaf_of_the_walk<T, Path>> walk{each};
    const decode_result of_the_walk =
        read_at_the_schema_path<types_are_checked, true, Path, 0, T>(bytes, bytes, arguments, walk);
    if (of_the_walk.ec != errc{}) [[unlikely]]
        return of_the_walk;
    return {walk.place_of_the_first_array, errc{}};
}
}

namespace schema
{

/// Calls `each` once for every item that `path` names in a `T` at the start of `encoded`, in the order of the
/// bytes: `cbor::schema::at_path<lot, "$.cars[*].engine.cc">(encoded, each)`. This form is taken where `path`
/// holds a wildcard selector (a star in brackets or after a dot) or an array slice selector
/// (`start:end:step` in brackets, each part optional, as RFC 9535 section 2.3.4 says; a negative step does
/// not compile), on a `std::vector` or a `std::array`. `each` takes the member that `path` names: a text as a
/// `std::string_view`, a byte string as a `std::span<const std::byte>`, every other type as a reference to
/// const, which is valid during the call only; what `each` returns is ignored. It checks the type of each
/// item that it reads. The walk goes forward only: an element or a member that starts before the end of the
/// bytes that the walk has read is an error, so the work is bounded by the size of `encoded`. An element in
/// which a `std::optional` on the way is empty, or which has no element at an index of `path`, gives no call
/// and no error. The call ends at the first error, after the calls for the items before it. After a success,
/// the offset of the result is the place of the first container that a selector stands on.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(const R &encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The same for a member that `each` gets as a view into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(R &encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result at_path(R encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The walk for a peer that the program trusts. It checks that each place lies inside `encoded`, each index
/// and each selector against the count of its container, and that the walk goes forward only; it does not
/// check a type.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result unverified_at_path(const R &encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// The same for a member that `each` gets as a view into `encoded`.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result unverified_at_path(R &encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <detail::schema_struct T, path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr decode_result unverified_at_path(R encoded, F &&each, Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// Overwrites the one member that `path` names in the `T` at the start of `encoded` with `member`, where the
/// bytes stand: `cbor::schema::replace_at_path<car, "$.engine.cc">(encoded, cc)`. No other byte changes, and
/// the bytes keep their size. `path` holds names of members of a fixed size and written indices into a
/// `std::array` of items, and the member that it names has a fixed size; a path through a text, a
/// `std::vector`, a `std::optional` or a `std::variant`, and an element of a `std::array` of numbers, do not
/// compile. `member` has the type of the member exactly. It checks that the fixed part of `T` lies inside
/// `encoded`, and the heads that the checked read of the same path compares: of each struct and `std::array` on
/// the way, and of the member; it does not check the other members. After an error nothing was written. After
/// a success, the offset of the result is the place of the member. It throws `std::invalid_argument` for a
/// `std::chrono::year_month_day` that is no date of the calendar, and then nothing was written. A `std::span`
/// of a fixed extent below the size of the fixed part of `T` does not compile.
template <detail::schema_struct T, path_expression path, byte B, std::size_t N, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr decode_result replace_at_path(std::span<B, N> encoded, const V &member)
{
    constexpr std::size_t size = detail::size_of_the_fixed_part<T>();
    constexpr std::size_t place = detail::item_at_the_path<T, path, 0>::place;
    constexpr std::size_t size_of_the_member = detail::encoded_size_of<V>();
    detail::front_and_rest<B> fixed = detail::split_at(detail::start_at(std::span<const B>{encoded}), size);
    if (!fixed.rest) [[unlikely]]
        return {encoded.size(), errc::unexpected_end};
    detail::heads_are_compared<B, size> heads{fixed.front.template first<size>()};
    if (!detail::visit_the_heads_on_the_way<T, path, 0, 0>(heads)) [[unlikely]] {
        detail::first_place_that_fails<detail::heads_are_compared<B, size>> first_wrong_head{heads};
        detail::visit_the_heads_on_the_way<T, path, 0, 0>(first_wrong_head);
        return {first_wrong_head.found, errc::incorrect_type};
    }
    const std::array<std::byte, size_of_the_member> bytes = detail::encoded(member);
    const std::span<B, size_of_the_member> at_the_member =
        encoded.template first<size>().template subspan<place, size_of_the_member>();
    if constexpr (std::same_as<B, std::byte>)
        std::ranges::copy(bytes, at_the_member.begin());
    else
        std::ranges::transform(bytes, at_the_member.begin(), [](std::byte from) { return static_cast<B>(from); });
    return {place, errc{}};
}

/// The same for the bytes of a `std::vector`, which keeps its size.
template <detail::schema_struct T, path_expression path, byte B, class A, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr decode_result replace_at_path(std::vector<B, A> &encoded, const V &member)
{
    return replace_at_path<T, path>(std::span<B>{encoded}, member);
}

/// Reads the data item at the start of `encoded` into `destination`, and checks that each member has the type
/// that `T` states: one compare of the heads and one copy of the bytes. `encoded` may be longer than the item.
/// After an error, `destination` holds what it held before.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
constexpr decode_result decode(const R &encoded, archived<T> &destination) noexcept
{
    using B = std::ranges::range_value_t<R>;
    constexpr std::size_t size = detail::encoded_size_of<T>();
    const std::span<const B> all_bytes = detail::bytes_of(encoded);
    detail::front_and_rest<B> item = detail::split_at(detail::start_at(all_bytes), size);
    if (!item.rest) [[unlikely]]
        return {all_bytes.size(), errc::unexpected_end};
    const std::span<const B, size> all = item.front.template first<size>();
    if (!detail::the_layout_is_the_one_of<T>(all)) [[unlikely]]
        return detail::find_the_error_of_the_layout<T>(all);
    if constexpr (std::same_as<B, std::byte>)
        std::ranges::copy(all, destination.bytes.begin());
    else
        std::ranges::transform(all, destination.bytes.begin(), [](B from) { return static_cast<std::byte>(from); });
    return {size, errc{}};
}

/// Writes the bytes of `value` to the start of `destination`.
template <byte B, std::size_t N, detail::schema_struct_of_fixed_size T>
constexpr encode_result encode(std::span<B, N> destination, const archived<T> &value)
{
    detail::fixed_sink<B> sink{destination};
    sink.put(value.as_bytes());
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::output_too_small};
    return {sink.size, errc{}};
}

/// Appends the bytes of `value` to `destination`.
template <byte B, class A, detail::schema_struct_of_fixed_size T>
constexpr void encode(std::vector<B, A> &destination, const archived<T> &value)
{
    detail::growing_sink<B, A> sink{destination};
    sink.put(value.as_bytes());
}

}

namespace detail
{
template <class T>
CBOR_FLATTEN constexpr std::expected<schema::archived_view<T>, decode_result>
view_the_item_at_the_start(std::span<const std::byte> all_bytes) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<std::byte> item = split_at(start_at(all_bytes), size);
    if (!item.rest) [[unlikely]]
        return std::unexpected(decode_result{all_bytes.size(), errc::unexpected_end});
    const std::span<const std::byte, size> all = item.front.template first<size>();
    if (!the_layout_is_the_one_of<T>(all)) [[unlikely]]
        return std::unexpected(find_the_error_of_the_layout<T>(all));
    return schema::archived_view<T>{all};
}
}

namespace schema
{

/// Checks the data item at the start of `encoded` as `decode` checks it for a `T`, and gives a view of its
/// bytes; nothing is copied. `encoded` may be longer than the item. The error is the one that `decode` gives
/// for the same bytes. A temporary that owns its bytes does not compile as `encoded`: the view would outlive it.
template <detail::schema_struct_of_fixed_size T, range_of_bytes R>
    requires std::same_as<std::ranges::range_value_t<R>, std::byte> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr std::expected<archived_view<T>, decode_result> access(R &encoded CBOR_LIFETIMEBOUND) noexcept
{
    return detail::view_the_item_at_the_start<T>(std::span<const std::byte>{encoded});
}

/// The same check for the bytes that the view `encoded` points at.
template <detail::schema_struct_of_fixed_size T, range_of_bytes R>
    requires std::same_as<std::ranges::range_value_t<R>, std::byte> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R>
constexpr std::expected<archived_view<T>, decode_result> access(R encoded) noexcept
{
    return detail::view_the_item_at_the_start<T>(std::span<const std::byte>{encoded});
}
}
}

#endif
