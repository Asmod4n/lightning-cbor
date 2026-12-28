// cbor::schema: a plain struct of the user becomes CBOR in which every item has one fixed size, so the place
// of each member is known at compile time (RFC 8949, section 3). The bytes are well-formed and valid CBOR;
// they are not deterministically encoded in the sense of section 4.2, because a number keeps the width of its
// type. https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_SCHEMA_HPP
#define CBOR_SCHEMA_HPP

#include "core.hpp"
#include "members.hpp"
#include "path.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#if defined(__cpp_impl_reflection) && __has_include(<simd>)
#define CBOR_HAS_REFLECTION_AND_SIMD
#include <functional>
#include <simd>
#include <stdexcept>
#endif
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
static_assert(std::numeric_limits<std::size_t>::digits >= std::numeric_limits<std::uint32_t>::digits);

template <class T, class... Ts>
concept one_of = (std::same_as<T, Ts> || ...);

template <class T>
concept schema_unsigned = one_of<T, std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t>;

template <class T>
concept schema_signed = one_of<T, std::int8_t, std::int16_t, std::int32_t, std::int64_t>;

template <class T>
concept schema_null = std::same_as<T, std::nullptr_t> || std::same_as<T, std::monostate>;

template <class T>
concept schema_enumeration =
    enumeration_with_a_fixed_underlying_type<T> && !enumeration_that_names_a_tag<T> &&
    (schema_unsigned<std::underlying_type_t<T>> || schema_signed<std::underlying_type_t<T>>);

template <class T> struct type_on_the_wire : std::type_identity<T> {};
template <schema_enumeration T> struct type_on_the_wire<T> : std::underlying_type<T> {};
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
concept schema_leaf = schema_unsigned<T> || schema_signed<T> || schema_floating<T> || boolean<T> ||
                      schema_null<T> || schema_enumeration<T>;

template <class T>
concept tagged_wrapper = is_a_tagged_item<T> || tagged_standard_type<T>;

template <class T> struct content_of {};
template <class T, tag_of_the_type Tag> struct content_of<basic_tagged_item<T, Tag>> : std::type_identity<T> {
    static constexpr std::uint64_t number = Tag.number;
};
template <> struct content_of<std::chrono::sys_seconds> : std::type_identity<std::int64_t> {
    static constexpr std::uint64_t number = tag_of_an_epoch_based_time;
};
template <> struct content_of<std::chrono::year_month_day> : std::type_identity<std::int32_t> {
    static constexpr std::uint64_t number = tag_of_the_days_since_the_epoch;
};
template <class T> using content_of_t = typename content_of<T>::type;

template <major_type Major, std::uint64_t Argument>
inline constexpr auto head_on_the_wire = [] {
    constexpr shortest_head head = head_in_shortest_form(Major, Argument);
    std::array<std::byte, head.size> bytes{};
    std::ranges::copy(head.used(), bytes.begin());
    return bytes;
}();

template <std::size_t N, std::size_t M>
constexpr std::array<std::byte, N + M> concatenation_of(const std::array<std::byte, N> &first,
                                                        const std::array<std::byte, M> &second) noexcept
{
    std::array<std::byte, N + M> both{};
    std::ranges::copy(second, std::ranges::copy(first, both.begin()).out);
    return both;
}

template <std::array Bytes> struct heads_on_the_wire {};
struct days_of_a_date {};

template <class D> struct seconds_and_fraction_of_rfc9581 {};
template <duration_of_rfc9581 D>
inline constexpr auto heads_before_the_seconds_of_rfc9581 =
    concatenation_of(head_on_the_wire<major_type::map, count_of_pairs_of_rfc9581<D>>,
                     head_on_the_wire<major_type::unsigned_integer, key_of_the_base_time>);
template <duration_of_rfc9581 D>
inline constexpr auto key_of_the_fraction_of_rfc9581 =
    head_on_the_wire<major_type::negative_integer, argument_of_the_key_of_the_fraction_of<D>>;
inline constexpr std::size_t size_of_the_seconds = rfc8949::size_of_initial_byte + sizeof(std::int64_t);
template <duration_of_rfc9581 D>
inline constexpr std::size_t place_of_the_fraction_behind_the_seconds =
    size_of_the_seconds + key_of_the_fraction_of_rfc9581<D>.size();
template <duration_of_rfc9581 D>
inline constexpr std::size_t size_of_the_seconds_and_the_fraction =
    has_a_fraction_on_the_wire<D>
        ? place_of_the_fraction_behind_the_seconds<D> + rfc8949::size_of_initial_byte + sizeof(std::uint32_t)
        : size_of_the_seconds;

template <class T> inline constexpr bool has_a_fixed_size = schema_leaf<T>;
template <class E, std::size_t N>
inline constexpr bool has_a_fixed_size<std::array<E, N>> = has_a_fixed_size<E>;
template <std::size_t N> inline constexpr bool has_a_fixed_size<std::array<std::byte, N>> = true;
template <tagged_standard_type T> inline constexpr bool has_a_fixed_size<T> = true;
template <extended_time_or_duration T> inline constexpr bool has_a_fixed_size<T> = true;
template <class T, tag_of_the_type Tag>
inline constexpr bool has_a_fixed_size<basic_tagged_item<T, Tag>> = has_a_fixed_size<T>;
template <class T, std::size_t... I>
constexpr bool every_member_has_a_fixed_size(std::index_sequence<I...>) noexcept
{
    return (has_a_fixed_size<type_of_member<I, T>> && ...);
}
template <class T>
concept record = structure<T> || is_a_pair_or_a_tuple<T>;

template <record T>
inline constexpr bool has_a_fixed_size<T> =
    every_member_has_a_fixed_size<T>(std::make_index_sequence<count_of_members<T>>{});

template <class T> inline constexpr bool is_a_schema_type = schema_leaf<T>;
template <enumeration_that_names_a_tag T> consteval bool refuses_an_enumeration_with_a_tag() noexcept
{
    static_assert(false, "cbor: cbor::schema takes no enumeration with a tag");
    return false;
}
template <enumeration_that_names_a_tag T>
inline constexpr bool is_a_schema_type<T> = refuses_an_enumeration_with_a_tag<T>();
template <text_string T> inline constexpr bool is_a_schema_type<T> = true;
template <tagged_standard_type T> inline constexpr bool is_a_schema_type<T> = true;
template <extended_time_or_duration T> inline constexpr bool is_a_schema_type<T> = true;
template <class T, tag_of_the_type Tag>
inline constexpr bool is_a_schema_type<basic_tagged_item<T, Tag>> = is_a_schema_type<T>;
template <> inline constexpr bool is_a_schema_type<std::span<const std::byte>> = true;
template <class E, class A>
inline constexpr bool is_a_schema_type<std::vector<E, A>> =
    std::same_as<E, std::byte> || (!std::same_as<E, bool> && is_a_schema_type<E>);
template <class E, std::size_t N>
inline constexpr bool is_a_schema_type<std::array<E, N>> = is_a_schema_type<E>;
template <std::size_t N> inline constexpr bool is_a_schema_type<std::array<std::byte, N>> = true;
template <class E, class A>
inline constexpr bool is_a_schema_type<std::deque<E, A>> =
    !std::same_as<E, std::byte> && !std::same_as<E, bool> && is_a_schema_type<E>;
template <class E, class A>
inline constexpr bool is_a_schema_type<std::list<E, A>> =
    !std::same_as<E, std::byte> && !std::same_as<E, bool> && is_a_schema_type<E>;
template <class E>
inline constexpr bool is_a_schema_type<std::span<const E>> = !std::same_as<E, bool> && is_a_schema_type<E>;

template <class T>
inline constexpr bool is_a_sequence_of_any_count =
    is_a_vector<T> || is_a_deque_or_a_list<T> || is_a_span_of_const<T>;

template <class T>
inline constexpr bool is_a_schema_type<std::optional<T>> =
    is_a_schema_type<T> && !is_an_optional<T> && !schema_null<T>;
template <class... Ts>
inline constexpr bool is_a_schema_type<std::variant<Ts...>> =
    (is_a_schema_type<Ts> && ...) && std::in_range<std::uint8_t>(sizeof...(Ts));
template <map T>
inline constexpr bool is_a_schema_type<T> =
    is_a_schema_type<typename T::key_type> && is_a_schema_type<typename T::mapped_type> &&
    !schema_floating<typename T::key_type>;

template <class T>
concept schema_set = requires(T &value, typename T::key_type key) {
    requires std::same_as<typename T::key_type, typename T::value_type>;
    { value.insert(std::move(key)).second } -> std::convertible_to<bool>;
    value.clear();
    value.size();
} && !requires { typename T::container_type; } && !map<T>;

template <schema_set T>
inline constexpr bool is_a_schema_type<T> =
    is_a_schema_type<typename T::key_type> && !schema_floating<typename T::key_type>;

template <class T>
concept set_of_fixed_elements = schema_set<T> && has_a_fixed_size<typename T::key_type>;

template <class T>
concept map_of_fixed_pairs =
    map<T> && has_a_fixed_size<typename T::key_type> && has_a_fixed_size<typename T::mapped_type>;

template <class T>
concept sequence_of_dynamic_elements =
    (is_a_vector<T> || is_a_deque_or_a_list<T> || is_a_std_array<T>) && !byte_string<T> &&
    !byte_string_of_fixed_size<T> && !has_a_fixed_size<std::ranges::range_value_t<T>>;
template <class T, std::size_t... I>
constexpr bool every_member_is_a_schema_type(std::index_sequence<I...>) noexcept
{
    return (is_a_schema_type<type_of_member<I, T>> && ...);
}
template <class T> consteval bool refuses_a_member_with_a_tag_of_its_entry() noexcept
{
    constexpr bool has_one =
        a_member_has_a_tag_of_its_entry<T>(std::make_index_sequence<count_of_members<T>>{});
    static_assert(!has_one, "cbor: cbor::schema takes no member with a tag of its entry");
    return !has_one;
}
template <record T>
inline constexpr bool is_a_schema_type<T> =
    refuses_a_member_with_a_tag_of_its_entry<T>() &&
    every_member_is_a_schema_type<T>(std::make_index_sequence<count_of_members<T>>{});

template <class T>
concept schema_struct = structure<T> && is_a_schema_type<T> && std::default_initializable<T>;

template <class T>
concept tuple_in_order = is_a_pair_or_a_tuple<T> && !has_a_fixed_size<T>;

template <class T>
concept schema_struct_of_fixed_size = schema_struct<T> && has_a_fixed_size<T>;

template <class T>
concept schema_struct_of_dynamic_size = schema_struct<T> && !has_a_fixed_size<T>;

inline constexpr std::size_t size_of_an_offset = rfc8949::size_of_initial_byte + sizeof(std::uint32_t);

template <class T>
concept typed_std_array = is_a_std_array<T> && element_of_a_typed_array<typename T::value_type>;

template <class T>
concept typed_vector = is_a_sequence_of_any_count<T> && element_of_a_typed_array<typename T::value_type>;

inline constexpr std::size_t count_of_elements_in_a_block_of_a_typed_array = 256;

template <class T> constexpr std::uint64_t tag_number_of() noexcept
{
    if constexpr (structure<T>)
        return tag_number_of_the_struct<T>();
    else if constexpr (tagged_wrapper<T>)
        return content_of<T>::number;
    else if constexpr (extended_time_or_duration<T>)
        return tag_of_the_extended_type<T>;
    else if constexpr (schema_set<T>)
        return tag_of_a_set;
    else
        return tag_of_a_typed_array<typename T::value_type>();
}

template <class T>
inline constexpr bool stands_behind_a_tag =
    structure<T> || tagged_wrapper<T> || extended_time_or_duration<T> || schema_set<T> ||
    typed_std_array<T> || typed_vector<T>;

template <class T>
inline constexpr auto tag_head_of = [] {
    if constexpr (stands_behind_a_tag<T>)
        return head_on_the_wire<major_type::tag, tag_number_of<T>()>;
    else
        return std::array<std::byte, 0>{};
}();

template <extended_time_or_duration T>
inline constexpr std::size_t place_of_the_seconds_of_rfc9581 =
    tag_head_of<T>.size() +
    heads_before_the_seconds_of_rfc9581<typename duration_of_the_extended_type<T>::type>.size();

template <class T> constexpr std::size_t encoded_size_of() noexcept;

template <class T> constexpr std::size_t size_of_an_element() noexcept
{
    if constexpr (typed_std_array<T> || typed_vector<T>)
        return sizeof(typename T::value_type);
    else if constexpr (byte_string_of_fixed_size<T> || string<T>)
        return sizeof(std::byte);
    else if constexpr (map<T>)
        return encoded_size_of<typename T::key_type>() + encoded_size_of<typename T::mapped_type>();
    else
        return encoded_size_of<std::ranges::range_value_t<T>>();
}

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

template <class T, std::size_t... I>
constexpr std::size_t size_of_the_jump_table(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + size_in_the_jump_table<type_of_member<I, T>>());
}

template <class T, std::size_t... I>
constexpr std::size_t count_of_dynamic_members(std::index_sequence<I...>) noexcept
{
    return (std::size_t{0} + ... + (has_a_fixed_size<type_of_member<I, T>> ? 0 : 1));
}

template <class T> constexpr std::size_t count_of_items_of_the_struct() noexcept
{
    return count_of_members<T> + count_of_dynamic_members<T>(std::make_index_sequence<count_of_members<T>>{});
}

template <class T>
inline constexpr auto head_behind_the_tag_of = [] {
    if constexpr (typed_std_array<T>)
        return head_on_the_wire<major_type::byte_string,
                                std::tuple_size_v<T> * sizeof(typename T::value_type)>;
    else if constexpr (byte_string_of_fixed_size<T>)
        return head_on_the_wire<major_type::byte_string, std::tuple_size_v<T>>;
    else if constexpr (is_a_std_array<T>)
        return head_on_the_wire<major_type::array, std::tuple_size_v<T>>;
    else if constexpr (is_a_pair_or_a_tuple<T>)
        return head_on_the_wire<major_type::array, count_of_members<T>>;
    else
        return head_on_the_wire<major_type::array, count_of_items_of_the_struct<T>()>;
}();

template <class T>
inline constexpr auto heads_of = concatenation_of(tag_head_of<T>, head_behind_the_tag_of<T>);

template <class T> constexpr std::size_t size_of_the_fixed_part() noexcept
{
    const auto every_member = std::make_index_sequence<count_of_members<T>>{};
    return heads_of<T>.size() + sum_of_the_sizes_of_fixed_members<T>(every_member) +
           size_of_the_jump_table<T>(every_member);
}

template <class E> consteval std::size_t least_size_of_a_dynamic_element() noexcept
{
    if constexpr (structure<E>)
        return size_of_the_fixed_part<E>();
    else if constexpr (string<E>)
        return size_of_an_offset;
    else
        return rfc8949::size_of_initial_byte;
}

template <class T> constexpr std::size_t encoded_size_of() noexcept
{
    if constexpr (boolean<T> || schema_null<T>)
        return rfc8949::size_of_initial_byte;
    else if constexpr (schema_leaf<T>)
        return rfc8949::size_of_initial_byte + sizeof(T);
    else if constexpr (tagged_wrapper<T>)
        return tag_head_of<T>.size() + encoded_size_of<content_of_t<T>>();
    else if constexpr (extended_time_or_duration<T>)
        return place_of_the_seconds_of_rfc9581<T> +
               size_of_the_seconds_and_the_fraction<typename duration_of_the_extended_type<T>::type>;
    else if constexpr (is_a_std_array<T>)
        return heads_of<T>.size() + std::tuple_size_v<T> * size_of_an_element<T>();
    else
        return size_of_the_fixed_part<T>();
}

template <class T, std::size_t I> constexpr std::size_t offset_of_the_element() noexcept
{
    return heads_of<T>.size() + I * size_of_an_element<T>();
}

template <class T, std::size_t I> constexpr std::size_t offset_of_the_member() noexcept
{
    if constexpr (has_a_fixed_size<type_of_member<I, T>>)
        return heads_of<T>.size() + sum_of_the_sizes_of_fixed_members<T>(std::make_index_sequence<I>{});
    else
        return heads_of<T>.size() +
               sum_of_the_sizes_of_fixed_members<T>(std::make_index_sequence<count_of_members<T>>{}) +
               size_of_the_jump_table<T>(std::make_index_sequence<I>{});
}

template <std::size_t At> using place_at = std::integral_constant<std::size_t, At>;

template <class T, std::size_t At, class Give> constexpr bool visit_the_heads_of_the_struct(Give &give)
{
    if constexpr (stands_behind_a_tag<T>) {
        if (!give(heads_on_the_wire<tag_head_of<T>>{}, place_at<At>{}))
            return false;
    }
    return give(heads_on_the_wire<head_behind_the_tag_of<T>>{}, place_at<At + tag_head_of<T>.size()>{});
}

template <class T, std::size_t At, class Give> constexpr bool visit_the_layout(Give &give)
{
    if constexpr (schema_leaf<T>) {
        return give(std::type_identity<T>{}, place_at<At>{});
    } else if constexpr (tagged_wrapper<T>) {
        constexpr std::size_t place_of_the_content = At + tag_head_of<T>.size();
        if (!give(heads_on_the_wire<tag_head_of<T>>{}, place_at<At>{}) ||
            !visit_the_layout<content_of_t<T>, place_of_the_content>(give))
            return false;
        if constexpr (std::same_as<T, std::chrono::year_month_day>)
            return give(days_of_a_date{}, place_at<place_of_the_content>{});
        else
            return true;
    } else if constexpr (extended_time_or_duration<T>) {
        using D = typename duration_of_the_extended_type<T>::type;
        constexpr std::size_t place_of_the_seconds = At + place_of_the_seconds_of_rfc9581<T>;
        if (!give(heads_on_the_wire<tag_head_of<T>>{}, place_at<At>{}) ||
            !give(heads_on_the_wire<heads_before_the_seconds_of_rfc9581<D>>{},
                  place_at<At + tag_head_of<T>.size()>{}) ||
            !give(std::type_identity<std::int64_t>{}, place_at<place_of_the_seconds>{}))
            return false;
        if constexpr (has_a_fraction_on_the_wire<D>) {
            if (!give(heads_on_the_wire<key_of_the_fraction_of_rfc9581<D>>{},
                      place_at<place_of_the_seconds + size_of_the_seconds>{}) ||
                !give(std::type_identity<std::uint32_t>{},
                      place_at<place_of_the_seconds + place_of_the_fraction_behind_the_seconds<D>>{}))
                return false;
        }
        return give(seconds_and_fraction_of_rfc9581<D>{}, place_at<place_of_the_seconds>{});
    } else if constexpr (typed_std_array<T> || byte_string_of_fixed_size<T>) {
        return give(heads_on_the_wire<heads_of<T>>{}, place_at<At>{});
    } else if constexpr (is_a_std_array<T>) {
        if (!give(heads_on_the_wire<heads_of<T>>{}, place_at<At>{}))
            return false;
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (visit_the_layout<typename T::value_type, At + offset_of_the_element<T, I>()>(give) &&
                    ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        if (!visit_the_heads_of_the_struct<T, At>(give))
            return false;
        const auto visit_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                return visit_the_layout<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(give);
            else
                return give(std::type_identity<std::uint32_t>{},
                            place_at<At + offset_of_the_member<T, I>()>{});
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

template <std::size_t At, byte B, std::size_t N>
constexpr std::uint8_t byte_at(std::span<const B, N> all) noexcept
{
    return to_uint8(part<At, rfc8949::size_of_initial_byte>(all).front());
}

template <std::unsigned_integral U, std::size_t At, byte B, std::size_t N>
CBOR_ALWAYS_INLINE CBOR_FLATTEN constexpr U argument_after_the_head_at(std::span<const B, N> all) noexcept
{
    if constexpr (sizeof(U) == sizeof(std::uint8_t)) {
        return byte_at<At + rfc8949::size_of_initial_byte>(all);
    } else {
        std::array<B, sizeof(U)> in_network_byte_order{};
        std::ranges::copy(part<At + rfc8949::size_of_initial_byte, sizeof(U)>(all),
                          in_network_byte_order.begin());
        const U loaded = std::bit_cast<U>(in_network_byte_order);
        return std::endian::native == std::endian::little ? std::byteswap(loaded) : loaded;
    }
}

inline constexpr std::uint8_t bit_of_the_negative_major_type =
    initial_byte_of(major_type::negative_integer, 0);
inline constexpr std::uint8_t every_bit = std::numeric_limits<std::uint8_t>::max();
inline constexpr std::uint8_t bit_of_the_sign = std::uint8_t{1} << (rfc8949::bits_of_a_byte - 1);
inline constexpr std::uint8_t bits_of_a_bool = rfc8949::information_of_false ^ rfc8949::information_of_true;

template <schema_leaf T> constexpr std::uint8_t head_of() noexcept
{
    if constexpr (schema_null<T>)
        return to_uint8(data_item_of(nullptr).front());
    else if constexpr (schema_float16<T>)
        return to_uint8(head_in_native_width(major_type::simple_or_float, std::uint16_t{0}).front());
    else
        return to_uint8(data_item_of(type_on_the_wire_t<T>{}).front());
}

template <schema_leaf T> constexpr std::uint8_t mask_of_the_head_of() noexcept
{
    if constexpr (schema_signed<type_on_the_wire_t<T>>)
        return every_bit ^ bit_of_the_negative_major_type;
    else if constexpr (boolean<T>)
        return every_bit ^ bits_of_a_bool;
    else
        return every_bit;
}

template <byte B, std::size_t N> struct heads_are_compared {
    std::span<const B, N> all;
    template <class T, std::size_t At>
    constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        return (byte_at<At>(all) & mask_of_the_head_of<T>()) == head_of<T>();
    }
    template <std::array Heads, std::size_t At>
    constexpr bool operator()(heads_on_the_wire<Heads>, place_at<At>) const noexcept
    {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            return ((byte_at<At + I>(all) == to_uint8(std::get<I>(Heads))) && ...);
        }(std::make_index_sequence<Heads.size()>{});
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) const noexcept
    {
        return true;
    }
};

template <class T, std::size_t At, byte B, std::size_t N>
constexpr void load(std::span<const B, N> all, T &value) noexcept;

template <duration_of_rfc9581 D, std::size_t At, byte B, std::size_t N>
constexpr seconds_and_fraction seconds_and_fraction_at(std::span<const B, N> all) noexcept
{
    seconds_and_fraction found{};
    load<std::int64_t, At>(all, found.seconds);
    if constexpr (has_a_fraction_on_the_wire<D>)
        found.fraction = std::int64_t{
            argument_after_the_head_at<std::uint32_t, At + place_of_the_fraction_behind_the_seconds<D>>(all)};
    return found;
}

template <byte B, std::size_t N> struct arguments_are_held_against_their_types {
    std::span<const B, N> all;
    template <class T, std::size_t At>
    constexpr bool operator()(std::type_identity<T>, place_at<At>) const noexcept
    {
        if constexpr (schema_signed<type_on_the_wire_t<T>>)
            return std::in_range<type_on_the_wire_t<T>>(
                argument_after_the_head_at<std::make_unsigned_t<type_on_the_wire_t<T>>, At>(all));
        else
            return true;
    }
    template <class D, std::size_t At>
    constexpr bool operator()(seconds_and_fraction_of_rfc9581<D>, place_at<At>) const noexcept
    {
        const seconds_and_fraction found = seconds_and_fraction_at<D, At>(all);
        return found.fraction <= greatest_fraction_of_a_second_of<D> &&
               found >= least_seconds_and_fraction_of<D> && found <= greatest_seconds_and_fraction_of<D>;
    }
    template <std::size_t At> constexpr bool operator()(days_of_a_date, place_at<At>) const noexcept
    {
        std::int32_t days{};
        load<std::int32_t, At>(all, days);
        return the_days_give_a_date(days);
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) const noexcept
    {
        return true;
    }
};

template <class Check> struct first_place_that_fails {
    Check check;
    std::size_t found = 0;
    template <class What, std::size_t At> constexpr bool operator()(What what, place_at<At> at) noexcept
    {
        found = At;
        return check(what, at);
    }
};

template <class T, std::size_t At, byte B, std::size_t N>
constexpr void load(std::span<const B, N> all, T &value) noexcept
{
    if constexpr (schema_enumeration<T>) {
        std::underlying_type_t<T> integer{};
        load<std::underlying_type_t<T>, At>(all, integer);
        value = T{integer};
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
        load<content_of_t<T>, At + tag_head_of<T>.size()>(all, value.content);
    } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        std::int64_t seconds{};
        load<std::int64_t, At + tag_head_of<T>.size()>(all, seconds);
        value = T{std::chrono::seconds{seconds}};
    } else if constexpr (std::same_as<T, std::chrono::year_month_day>) {
        std::int32_t days{};
        load<std::int32_t, At + tag_head_of<T>.size()>(all, days);
        value = T{std::chrono::sys_days{std::chrono::days{saturating_days(days)}}};
    } else if constexpr (extended_time_or_duration<T>) {
        using D = typename duration_of_the_extended_type<T>::type;
        seconds_and_fraction found = seconds_and_fraction_at<D, At + place_of_the_seconds_of_rfc9581<T>>(all);
        found.fraction = std::min(found.fraction, greatest_fraction_of_a_second_of<D>);
        value = T{duration_of_seconds_and_fraction_in_range<D>(
            std::clamp(found, least_seconds_and_fraction_of<D>, greatest_seconds_and_fraction_of<D>))};
    } else if constexpr (boolean<T>) {
        value = (byte_at<At>(all) & bits_of_a_bool) != 0;
    } else if constexpr (schema_null<T>) {
        value = T{};
    } else if constexpr (typed_std_array<T>) {
        constexpr std::size_t size = std::tuple_size_v<T> * size_of_an_element<T>();
        copy_the_elements_from(std::span<const B>{part<At + heads_of<T>.size(), size>(all)},
                               std::span<typename T::value_type>{value});
    } else if constexpr (byte_string_of_fixed_size<T>) {
        constexpr std::size_t size = std::tuple_size_v<T>;
        const std::span<const B, size> content = part<At + heads_of<T>.size(), size>(all);
        if constexpr (size == 0) {
            std::ignore = content;
        } else if consteval {
            std::ranges::transform(content, value.begin(), cast_to<std::byte>);
        } else {
            std::ranges::copy(view_as<std::byte, B>(content).template first<size>(), value.begin());
        }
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

template <class T> struct filled_in_one_piece {
    T item{};
};
template <class T> inline constexpr bool is_filled_in_one_piece = false;
template <class T> inline constexpr bool is_filled_in_one_piece<filled_in_one_piece<T>> = true;

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
template <class T, std::size_t I>
inline constexpr std::size_t place_in_the_object_of_member = [] {
    const std::ptrdiff_t bytes = std::meta::offset_of(public_members_of<T>[I]).bytes;
    if (!std::in_range<std::size_t>(bytes))
        throw std::logic_error("cbor: a member has a place before its object");
    return static_cast<std::size_t>(bytes);
}();

template <class M>
concept part_of_a_word =
    schema_unsigned<M> || schema_signed<M> || boolean<M> || floating_point<M> || schema_enumeration<M>;

inline constexpr std::size_t words_of_a_vector = 4;
inline constexpr std::size_t bytes_of_a_word = sizeof(std::uint64_t);

template <class T, std::size_t I>
inline constexpr bool member_lies_in_one_word =
    part_of_a_word<type_of_member<I, T>> && !std::meta::is_bit_field(public_members_of<T>[I]) &&
    place_in_the_object_of_member<T, I> % bytes_of_a_word + sizeof(type_of_member<I, T>) <= bytes_of_a_word;

template <class T, std::size_t... I>
constexpr bool every_member_lies_in_one_word(std::index_sequence<I...>) noexcept
{
    return (member_lies_in_one_word<T, I> && ...);
}

template <class T>
concept struct_of_whole_words =
    std::endian::native == std::endian::little && structure<T> && !lists_its_members<T> &&
    std::is_trivially_copyable_v<T> && sizeof(T) % bytes_of_a_word == 0 &&
    sizeof(T) / bytes_of_a_word >= words_of_a_vector &&
    every_member_lies_in_one_word<T>(std::make_index_sequence<count_of_members<T>>{});

template <part_of_a_word M> constexpr std::uint64_t bits_in_the_object_of(M value) noexcept
{
    if constexpr (schema_enumeration<M>)
        return bits_in_the_object_of(std::to_underlying(value));
    else if constexpr (boolean<M>)
        return value ? 1 : 0;
    else if constexpr (std::same_as<M, float>)
        return std::bit_cast<std::uint32_t>(value);
    else if constexpr (std::same_as<M, double>)
        return std::bit_cast<std::uint64_t>(value);
    else
        return static_cast<std::make_unsigned_t<M>>(value);
}

template <struct_of_whole_words T, std::size_t At, byte B, std::size_t N>
constexpr void load_in_one_piece(std::span<const B, N> all, T &value) noexcept
{
    if consteval {
        load<T, At>(all, value);
    } else {
        constexpr std::size_t words = sizeof(T) / bytes_of_a_word;
        const auto word = [&]<std::size_t W, std::size_t... I>(std::in_place_index_t<W>,
                                                               std::index_sequence<I...>) {
            const auto part = [&]<std::size_t J>(std::in_place_index_t<J>) -> std::uint64_t {
                if constexpr (place_in_the_object_of_member<T, J> / bytes_of_a_word == W) {
                    type_of_member<J, T> loaded{};
                    load<type_of_member<J, T>, At + offset_of_the_member<T, J>()>(all, loaded);
                    return bits_in_the_object_of(loaded)
                           << (rfc8949::bits_of_a_byte *
                               (place_in_the_object_of_member<T, J> % bytes_of_a_word));
                } else {
                    return 0;
                }
            };
            return (part(std::in_place_index<I>) | ... | std::uint64_t{0});
        };
        const std::array<std::uint64_t, words> made = [&]<std::size_t... W>(std::index_sequence<W...>) {
            return std::array<std::uint64_t, words>{
                word(std::in_place_index<W>, std::make_index_sequence<count_of_members<T>>{})...};
        }(std::make_index_sequence<words>{});
        constexpr std::size_t words_in_vectors = words / words_of_a_vector * words_of_a_vector;
        std::array<std::uint64_t, words> image;
        for (std::size_t first = 0; first < words_in_vectors; first += words_of_a_vector) {
            const std::simd::vec<std::uint64_t, words_of_a_vector> wide(
                [&](int i) { return element_at(made, first + static_cast<std::size_t>(i)); });
            std::simd::unchecked_store(wide,
                                       std::span{image}.subspan(first).template first<words_of_a_vector>());
        }
        std::ranges::copy(std::span{made}.subspan(words_in_vectors),
                          std::span{image}.subspan(words_in_vectors).begin());
        std::ranges::copy(std::as_bytes(std::span{image}),
                          std::as_writable_bytes(std::span<T, 1>{std::addressof(value), 1}).begin());
    }
}

template <class F, class Leaf>
concept takes_its_item_by_value = requires(F &each) {
    []<class R>(std::type_identity<std::function<R(Leaf)>>) {
    }(std::type_identity<decltype(std::function{each})>{});
};

template <class F, class Leaf>
using leaf_that_the_walk_fills =
    std::conditional_t<struct_of_whole_words<Leaf> && takes_its_item_by_value<F, Leaf>,
                       filled_in_one_piece<Leaf>, Leaf>;
#else
template <class F, class Leaf> using leaf_that_the_walk_fills = Leaf;
#endif

template <std::size_t At, std::size_t N, std::size_t Size>
constexpr void store_the_bytes(std::span<std::byte, N> out, const std::array<std::byte, Size> &bytes) noexcept
{
    std::ranges::copy(bytes, out.template subspan<At, Size>().begin());
}

template <class T, std::size_t At, std::size_t N>
constexpr void store(std::span<std::byte, N> out, const T &value)
{
    if constexpr (schema_enumeration<T>) {
        store<std::underlying_type_t<T>, At>(out, std::to_underlying(value));
    } else if constexpr (schema_null<T>) {
        store_the_bytes<At>(out, data_item_of(nullptr));
    } else if constexpr (schema_float16<T>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint16_t>(value));
    } else if constexpr (tagged_wrapper<T>) {
        constexpr std::size_t place_of_the_content = At + tag_head_of<T>.size();
        store_the_bytes<At>(out, tag_head_of<T>);
        if constexpr (is_a_tagged_item<T>) {
            store<content_of_t<T>, place_of_the_content>(out, value.content);
        } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
            store<std::int64_t, place_of_the_content>(out, std::int64_t{value.time_since_epoch().count()});
        } else {
            if (!value.ok()) [[unlikely]]
                throw_invalid_argument(date_is_not_valid);
            store<std::int32_t, place_of_the_content>(
                out, saturating_days(std::chrono::sys_days{value}.time_since_epoch().count()));
        }
    } else if constexpr (schema_unsigned<T>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::unsigned_integer, value);
    } else if constexpr (schema_signed<T>) {
        using argument = std::make_unsigned_t<T>;
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     value < 0 ? major_type::negative_integer : major_type::unsigned_integer,
                                     static_cast<argument>(value < 0 ? ~static_cast<std::uint64_t>(value)
                                                                     : static_cast<std::uint64_t>(value)));
    } else if constexpr (std::same_as<T, float>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint32_t>(value));
    } else if constexpr (std::same_as<T, double>) {
        put_the_head_in_native_width(out.template subspan<At, encoded_size_of<T>()>(),
                                     major_type::simple_or_float, std::bit_cast<std::uint64_t>(value));
    } else if constexpr (extended_time_or_duration<T>) {
        using D = typename duration_of_the_extended_type<T>::type;
        D since{};
        if constexpr (is_an_extended_time<T>)
            since = value.time_since_epoch();
        else
            since = value;
        const seconds_and_fraction parts = seconds_and_fraction_of(since);
        constexpr std::size_t place_of_the_seconds = At + place_of_the_seconds_of_rfc9581<T>;
        constexpr std::array heads_before_the_seconds =
            concatenation_of(tag_head_of<T>, heads_before_the_seconds_of_rfc9581<D>);
        store_the_bytes<At>(out, heads_before_the_seconds);
        store<std::int64_t, place_of_the_seconds>(out, parts.seconds);
        if constexpr (has_a_fraction_on_the_wire<D>) {
            store_the_bytes<place_of_the_seconds + size_of_the_seconds>(out,
                                                                        key_of_the_fraction_of_rfc9581<D>);
            store<std::uint32_t, place_of_the_seconds + place_of_the_fraction_behind_the_seconds<D>>(
                out, static_cast<std::uint32_t>(
                         std::clamp<std::int64_t>(parts.fraction, 0, greatest_fraction_of_a_second_of<D>)));
        }
    } else if constexpr (schema_leaf<T>) {
        store_the_bytes<At>(out, data_item_of(value));
    } else if constexpr (typed_std_array<T>) {
        constexpr std::size_t size_of_one = size_of_an_element<T>();
        store_the_bytes<At>(out, heads_of<T>);
        std::span<std::byte> rest =
            out.template subspan<At + heads_of<T>.size(), std::tuple_size_v<T> * size_of_one>();
        for (const typename T::value_type element : value) {
            std::ranges::copy(little_endian_bytes_of(element), rest.template first<size_of_one>().begin());
            rest = rest.subspan(size_of_one);
        }
    } else if constexpr (byte_string_of_fixed_size<T>) {
        store_the_bytes<At>(out, heads_of<T>);
        store_the_bytes<At + heads_of<T>.size()>(out, value);
    } else if constexpr (is_a_std_array<T>) {
        store_the_bytes<At>(out, heads_of<T>);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (store<typename T::value_type, At + offset_of_the_element<T, I>()>(out, std::get<I>(value)), ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        store_the_bytes<At>(out, heads_of<T>);
        const auto store_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>)
                store<type_of_member<I, T>, At + offset_of_the_member<T, I>()>(out, member<I>(value));
        };
        [&]<std::size_t... I> CBOR_ALWAYS_INLINE(std::index_sequence<I...>) {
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

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)

inline constexpr std::size_t bytes_of_the_widest_vector = 64;
inline constexpr std::size_t least_count_of_elements_of_a_byte_shuffle = 4;

template <class T> constexpr bool every_value_is_a_run_of_bytes_in_memory() noexcept;

template <class T, std::size_t... I>
constexpr bool every_member_is_a_run_of_bytes_in_memory(std::index_sequence<I...>) noexcept
{
    return ((every_value_is_a_run_of_bytes_in_memory<type_of_member<I, T>>() &&
             !std::meta::is_bit_field(public_members_of<T>[I])) &&
            ...);
}

template <class T> constexpr bool every_value_is_a_run_of_bytes_in_memory() noexcept
{
    if constexpr (schema_leaf<T>)
        return true;
    else if constexpr (std::same_as<T, std::chrono::sys_seconds>)
        return sizeof(T) == sizeof(std::int64_t);
    else if constexpr (is_a_std_array<T>)
        return std::tuple_size_v<T> > 0 &&
               sizeof(T) == std::tuple_size_v<T> * sizeof(typename T::value_type) &&
               (typed_std_array<T> || byte_string_of_fixed_size<T> ||
                every_value_is_a_run_of_bytes_in_memory<typename T::value_type>());
    else if constexpr (schema_struct_of_fixed_size<T>)
        return !lists_its_members<T> && std::is_trivially_copyable_v<T> &&
               every_member_is_a_run_of_bytes_in_memory<T>(std::make_index_sequence<count_of_members<T>>{});
    else
        return false;
}

template <class E>
concept element_of_a_byte_shuffle =
    std::endian::native == std::endian::little && schema_struct_of_fixed_size<E> &&
    every_value_is_a_run_of_bytes_in_memory<E>() && sizeof(E) <= bytes_of_the_widest_vector &&
    encoded_size_of<E>() <= bytes_of_the_widest_vector;

inline constexpr std::uint8_t no_byte_of_memory = 0xff;

using table_of_a_byte_shuffle = std::array<std::uint8_t, bytes_of_the_widest_vector>;

struct tables_of_a_byte_shuffle {
    table_of_a_byte_shuffle frame{};
    table_of_a_byte_shuffle from_which_byte_of_memory{};
    table_of_a_byte_shuffle sign_from_which_byte_of_memory{};
    table_of_a_byte_shuffle change_for_a_negative{};
    table_of_a_byte_shuffle from_which_byte_of_the_wire{};
    table_of_a_byte_shuffle head_from_which_byte_of_the_wire{};
    table_of_a_byte_shuffle bits_that_memory_keeps{};
    table_of_a_byte_shuffle bits_that_every_value_has{};
    table_of_a_byte_shuffle value_of_those_bits{};
    bool has_a_signed_integer = false;

    constexpr void copy_a_byte_between(std::size_t place_on_the_wire, std::size_t place_in_memory)
    {
        element_at(frame, place_on_the_wire) = 0;
        element_at(from_which_byte_of_memory, place_on_the_wire) = static_cast<std::uint8_t>(place_in_memory);
        element_at(from_which_byte_of_the_wire, place_in_memory) =
            static_cast<std::uint8_t>(place_on_the_wire);
        element_at(bits_that_memory_keeps, place_in_memory) = every_bit;
        element_at(bits_that_every_value_has, place_on_the_wire) = 0;
        element_at(value_of_those_bits, place_on_the_wire) = 0;
    }
};

template <class T>
constexpr void fill_the_tables_of_a_byte_shuffle(tables_of_a_byte_shuffle &tables,
                                                 std::size_t place_on_the_wire, std::size_t place_in_memory)
{
    if constexpr (schema_enumeration<T>) {
        fill_the_tables_of_a_byte_shuffle<std::underlying_type_t<T>>(tables, place_on_the_wire,
                                                                     place_in_memory);
    } else if constexpr (schema_null<T>) {
    } else if constexpr (boolean<T>) {
        tables.copy_a_byte_between(place_on_the_wire, place_in_memory);
        element_at(tables.frame, place_on_the_wire) = head_of<T>();
        element_at(tables.bits_that_memory_keeps, place_in_memory) = bits_of_a_bool;
        element_at(tables.bits_that_every_value_has, place_on_the_wire) = mask_of_the_head_of<T>();
        element_at(tables.value_of_those_bits, place_on_the_wire) = head_of<T>();
    } else if constexpr (element_of_a_typed_array<T>) {
        const std::size_t most_significant = place_in_memory + sizeof(T) - 1;
        const std::size_t place_of_the_argument = place_on_the_wire + rfc8949::size_of_initial_byte;
        for (std::size_t k = 0; k < sizeof(T); ++k)
            tables.copy_a_byte_between(place_of_the_argument + k, most_significant - k);
        if constexpr (schema_signed<T>) {
            tables.has_a_signed_integer = true;
            element_at(tables.frame, place_on_the_wire) = head_of<T>();
            element_at(tables.change_for_a_negative, place_on_the_wire) = bit_of_the_negative_major_type;
            element_at(tables.sign_from_which_byte_of_memory, place_on_the_wire) =
                static_cast<std::uint8_t>(most_significant);
            element_at(tables.bits_that_every_value_has, place_on_the_wire) = mask_of_the_head_of<T>();
            element_at(tables.value_of_those_bits, place_on_the_wire) = head_of<T>();
            element_at(tables.bits_that_every_value_has, place_of_the_argument) = bit_of_the_sign;
            for (std::size_t k = 0; k < sizeof(T); ++k) {
                element_at(tables.change_for_a_negative, place_of_the_argument + k) = every_bit;
                element_at(tables.sign_from_which_byte_of_memory, place_of_the_argument + k) =
                    static_cast<std::uint8_t>(most_significant);
                element_at(tables.head_from_which_byte_of_the_wire, place_in_memory + k) =
                    static_cast<std::uint8_t>(place_on_the_wire);
            }
        }
    } else if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        fill_the_tables_of_a_byte_shuffle<std::int64_t>(tables, place_on_the_wire + tag_head_of<T>.size(),
                                                        place_in_memory);
    } else if constexpr (typed_std_array<T> || byte_string_of_fixed_size<T>) {
        for (std::size_t k = 0; k < sizeof(T); ++k)
            tables.copy_a_byte_between(place_on_the_wire + heads_of<T>.size() + k, place_in_memory + k);
    } else if constexpr (is_a_std_array<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (fill_the_tables_of_a_byte_shuffle<typename T::value_type>(
                 tables, place_on_the_wire + offset_of_the_element<T, I>(),
                 place_in_memory + I * sizeof(typename T::value_type)),
             ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (fill_the_tables_of_a_byte_shuffle<type_of_member<I, T>>(
                 tables, place_on_the_wire + offset_of_the_member<T, I>(),
                 place_in_memory + place_in_the_object_of_member<T, I>),
             ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <element_of_a_byte_shuffle E>
inline constexpr tables_of_a_byte_shuffle tables_of_the_byte_shuffle_of = [] {
    tables_of_a_byte_shuffle tables{};
    tables.from_which_byte_of_memory.fill(no_byte_of_memory);
    tables.sign_from_which_byte_of_memory.fill(no_byte_of_memory);
    tables.from_which_byte_of_the_wire.fill(no_byte_of_memory);
    tables.head_from_which_byte_of_the_wire.fill(no_byte_of_memory);
    std::ranges::transform(encoded(E{}), tables.frame.begin(), cast_to<std::uint8_t>);
    std::ranges::fill(std::span{tables.bits_that_every_value_has}.first(encoded_size_of<E>()), every_bit);
    std::ranges::copy(std::span{tables.frame}.first(encoded_size_of<E>()),
                      tables.value_of_those_bits.begin());
    fill_the_tables_of_a_byte_shuffle<E>(tables, 0, 0);
    return tables;
}();

inline constexpr unsigned bits_above_the_bit_of_the_negative_major_type =
    rfc8949::bits_of_a_byte - 1 - rfc8949::bits_of_additional_information;

inline constexpr std::size_t bytes_of_a_vector_of_the_target = std::simd::vec<std::int8_t>::size();
inline constexpr std::size_t least_bytes_of_a_vector_of_a_byte_shuffle = 16;
inline constexpr unsigned bits_below_the_sign_bit_of_a_byte = rfc8949::bits_of_a_byte - 1;
inline constexpr bool the_target_has_vectors_for_a_byte_shuffle =
    bytes_of_a_vector_of_the_target >= least_bytes_of_a_vector_of_a_byte_shuffle &&
    bytes_of_the_widest_vector % bytes_of_a_vector_of_the_target == 0;

template <std::size_t L> using vector_of_signed_bytes = std::simd::vec<std::int8_t, static_cast<int>(L)>;
template <std::size_t L> using vector_of_unsigned_bytes = std::simd::vec<std::uint8_t, static_cast<int>(L)>;

template <std::size_t L>
CBOR_ALWAYS_INLINE inline vector_of_signed_bytes<L>
vector_of_the_bytes(std::span<const std::byte, L> from) noexcept
{
    std::array<std::byte, L> bytes;
    std::copy(from.begin(), from.end(), bytes.begin());
    return std::bit_cast<vector_of_signed_bytes<L>>(bytes);
}

template <std::size_t L>
CBOR_ALWAYS_INLINE inline void copy_a_vector_to_the_bytes(std::span<std::byte, L> to,
                                                          const vector_of_signed_bytes<L> &from) noexcept
{
    std::array<std::int8_t, L> bytes;
    std::simd::unchecked_store(from, bytes);
    const std::span<const std::byte, L> stored = std::as_bytes(std::span{bytes});
    std::copy(stored.begin(), stored.end(), to.begin());
}

template <std::size_t L, std::size_t At>
CBOR_ALWAYS_INLINE inline vector_of_signed_bytes<L>
vector_of_a_table(const table_of_a_byte_shuffle &table) noexcept
{
    return vector_of_the_bytes<L>(std::as_bytes(std::span{table}.template subspan<At, L>()));
}

template <class E, table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table>
constexpr std::uint8_t source_of_the_byte_at(std::size_t place_in_the_destination) noexcept
{
    if (place_in_the_destination >= bytes_of_the_widest_vector)
        return no_byte_of_memory;
    return (tables_of_the_byte_shuffle_of<E>.*Table)[place_in_the_destination];
}

template <class E, std::size_t L, std::size_t Piece, std::size_t Window,
          table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table>
inline constexpr bool the_piece_takes_a_byte_of_the_window = [] {
    for (std::size_t i = 0; i < L; ++i) {
        const std::uint8_t from = source_of_the_byte_at<E, Table>(Piece * L + i);
        if (from != no_byte_of_memory && from / L == Window)
            return true;
    }
    return false;
}();

template <class E, std::size_t L>
inline constexpr std::size_t bytes_that_a_byte_shuffle_loads = (sizeof(E) + L - 1) / L * L;
template <class E, std::size_t L>
inline constexpr std::size_t bytes_that_a_byte_shuffle_stores = (encoded_size_of<E>() + L - 1) / L * L;

template <class E, std::size_t L, std::size_t Piece, table_of_a_byte_shuffle tables_of_a_byte_shuffle::*Table,
          std::size_t Size>
CBOR_ALWAYS_INLINE inline void take_the_bytes_of_the_windows(vector_of_signed_bytes<L> &piece,
                                                             std::span<const std::byte, Size> memory) noexcept
{
    using V = vector_of_signed_bytes<L>;
    const auto take = [&]<std::size_t Window> CBOR_ALWAYS_INLINE(std::in_place_index_t<Window>) {
        if constexpr (the_piece_takes_a_byte_of_the_window<E, L, Piece, Window, Table>) {
            V window = vector_of_the_bytes<L>(memory.template subspan<Window * L, L>());
            if constexpr (Table == &tables_of_a_byte_shuffle::sign_from_which_byte_of_memory)
                window = window >> bits_below_the_sign_bit_of_a_byte;
            piece |= std::simd::permute(window, [](int i) consteval {
                const std::uint8_t from =
                    source_of_the_byte_at<E, Table>(Piece * L + static_cast<std::size_t>(i));
                return from != no_byte_of_memory && from / L == Window ? static_cast<int>(from % L)
                                                                       : std::simd::zero_element;
            });
        }
    };
    [&]<std::size_t... Window> CBOR_ALWAYS_INLINE(std::index_sequence<Window...>) {
        (take(std::in_place_index<Window>), ...);
    }(std::make_index_sequence<Size / L>{});
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline void shuffle_the_bytes_of_one_element(
    std::span<std::byte, bytes_that_a_byte_shuffle_stores<E, L>> out,
    std::span<const std::byte, bytes_that_a_byte_shuffle_loads<E, L>> memory) noexcept
{
    using V = vector_of_signed_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    const auto put = [&]<std::size_t Piece> CBOR_ALWAYS_INLINE(std::in_place_index_t<Piece>) {
        V piece = vector_of_a_table<L, Piece * L>(tables.frame);
        take_the_bytes_of_the_windows<E, L, Piece, &tables_of_a_byte_shuffle::from_which_byte_of_memory>(
            piece, memory);
        if constexpr (tables.has_a_signed_integer) {
            V negative{};
            take_the_bytes_of_the_windows<E, L, Piece,
                                          &tables_of_a_byte_shuffle::sign_from_which_byte_of_memory>(negative,
                                                                                                     memory);
            piece ^= negative & vector_of_a_table<L, Piece * L>(tables.change_for_a_negative);
        }
        copy_a_vector_to_the_bytes<L>(out.template subspan<Piece * L, L>(), piece);
    };
    [&]<std::size_t... Piece> CBOR_ALWAYS_INLINE(std::index_sequence<Piece...>) {
        (put(std::in_place_index<Piece>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_stores<E, L> / L>{});
}

template <std::size_t Bytes, std::size_t Step>
constexpr std::size_t count_of_whole_runs_in(std::size_t size) noexcept
{
    return size >= Bytes ? (size - Bytes) / Step + 1 : 0;
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline std::size_t
shuffle_the_elements_that_lie_whole(std::span<std::byte> room, std::span<const E> elements) noexcept
{
    constexpr std::size_t size_of_one = encoded_size_of<E>();
    constexpr std::size_t bytes_of_a_load = bytes_that_a_byte_shuffle_loads<E, L>;
    constexpr std::size_t bytes_of_a_store = bytes_that_a_byte_shuffle_stores<E, L>;
    const std::span<const std::byte> memory = std::as_bytes(elements);
    const std::size_t count = std::min(count_of_whole_runs_in<bytes_of_a_load, sizeof(E)>(memory.size()),
                                       count_of_whole_runs_in<bytes_of_a_store, size_of_one>(room.size()));
    for (std::size_t i = 0; i < count; ++i)
        shuffle_the_bytes_of_one_element<E, L>(
            room.subspan(i * size_of_one).template first<bytes_of_a_store>(),
            memory.subspan(i * sizeof(E)).template first<bytes_of_a_load>());
    return count;
}

template <element_of_a_byte_shuffle E>
CBOR_FLATTEN std::size_t shuffle_the_first_elements(std::span<std::byte> room,
                                                    std::span<const E> elements) noexcept
{
    if constexpr (the_target_has_vectors_for_a_byte_shuffle)
        return shuffle_the_elements_that_lie_whole<E, bytes_of_a_vector_of_the_target>(room, elements);
    else
        return 0;
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline bool
the_wire_has_the_layout_of(std::span<const std::byte, bytes_that_a_byte_shuffle_stores<E, L>> wire) noexcept
{
    using V = vector_of_signed_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    V differing(std::int8_t{0});
    const auto compare = [&]<std::size_t Window> CBOR_ALWAYS_INLINE(std::in_place_index_t<Window>) {
        const V window = vector_of_the_bytes<L>(wire.template subspan<Window * L, L>());
        differing |= (window & vector_of_a_table<L, Window * L>(tables.bits_that_every_value_has)) ^
                     vector_of_a_table<L, Window * L>(tables.value_of_those_bits);
    };
    [&]<std::size_t... Window> CBOR_ALWAYS_INLINE(std::index_sequence<Window...>) {
        (compare(std::in_place_index<Window>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_stores<E, L> / L>{});
    return std::simd::none_of(differing != V(std::int8_t{0}));
}

template <class E, std::size_t L>
CBOR_ALWAYS_INLINE inline void shuffle_the_bytes_into_one_element(
    std::span<std::byte, bytes_that_a_byte_shuffle_loads<E, L>> memory,
    std::span<const std::byte, bytes_that_a_byte_shuffle_stores<E, L>> wire) noexcept
{
    using V = vector_of_signed_bytes<L>;
    using U = vector_of_unsigned_bytes<L>;
    constexpr const tables_of_a_byte_shuffle &tables = tables_of_the_byte_shuffle_of<E>;
    const auto put = [&]<std::size_t Piece> CBOR_ALWAYS_INLINE(std::in_place_index_t<Piece>) {
        V piece(std::int8_t{0});
        take_the_bytes_of_the_windows<E, L, Piece, &tables_of_a_byte_shuffle::from_which_byte_of_the_wire>(
            piece, wire);
        piece &= vector_of_a_table<L, Piece * L>(tables.bits_that_memory_keeps);
        if constexpr (tables.has_a_signed_integer) {
            V heads(std::int8_t{0});
            take_the_bytes_of_the_windows<E, L, Piece,
                                          &tables_of_a_byte_shuffle::head_from_which_byte_of_the_wire>(heads,
                                                                                                       wire);
            const V moved =
                std::bit_cast<V>(std::bit_cast<U>(heads) << bits_above_the_bit_of_the_negative_major_type);
            piece ^= moved >> bits_below_the_sign_bit_of_a_byte;
        }
        copy_a_vector_to_the_bytes<L>(memory.template subspan<Piece * L, L>(), piece);
    };
    [&]<std::size_t... Piece> CBOR_ALWAYS_INLINE(std::index_sequence<Piece...>) {
        (put(std::in_place_index<Piece>), ...);
    }(std::make_index_sequence<bytes_that_a_byte_shuffle_loads<E, L> / L>{});
}

template <bool types_are_checked, class E, std::size_t L>
CBOR_ALWAYS_INLINE inline std::size_t
load_the_elements_that_lie_whole(std::span<E> elements, std::span<const std::byte> wire) noexcept
{
    constexpr std::size_t size_of_one = encoded_size_of<E>();
    constexpr std::size_t bytes_in_memory = bytes_that_a_byte_shuffle_loads<E, L>;
    constexpr std::size_t bytes_on_the_wire = bytes_that_a_byte_shuffle_stores<E, L>;
    const std::span<std::byte> memory = std::as_writable_bytes(elements);
    const std::size_t count = std::min(count_of_whole_runs_in<bytes_in_memory, sizeof(E)>(memory.size()),
                                       count_of_whole_runs_in<bytes_on_the_wire, size_of_one>(wire.size()));
    for (std::size_t i = 0; i < count; ++i) {
        const auto of_the_element = wire.subspan(i * size_of_one).template first<bytes_on_the_wire>();
        if constexpr (types_are_checked) {
            if (!the_wire_has_the_layout_of<E, L>(of_the_element)) [[unlikely]]
                return i;
        }
        shuffle_the_bytes_into_one_element<E, L>(
            memory.subspan(i * sizeof(E)).template first<bytes_in_memory>(), of_the_element);
    }
    return count;
}

template <bool types_are_checked, element_of_a_byte_shuffle E>
CBOR_FLATTEN std::size_t load_the_first_elements(std::span<E> elements,
                                                 std::span<const std::byte> wire) noexcept
{
    if constexpr (the_target_has_vectors_for_a_byte_shuffle)
        return load_the_elements_that_lie_whole<types_are_checked, E, bytes_of_a_vector_of_the_target>(
            elements, wire);
    else
        return 0;
}
#endif

template <class T, byte B, std::size_t N>
CBOR_COLD constexpr decode_result find_the_error_of_the_layout(std::span<const B, N> all) noexcept
{
    first_place_that_fails<heads_are_compared<B, N>> heads{{all}};
    if (!visit_the_layout<T, 0>(heads))
        return {heads.found, errc::incorrect_type};
    first_place_that_fails<arguments_are_held_against_their_types<B, N>> arguments{{all}};
    visit_the_layout<T, 0>(arguments);
    return {arguments.found, errc::result_out_of_range};
}

template <std::size_t N> struct bits_of_a_layout {
    std::array<std::uint8_t, N> bits{};
    std::array<std::uint8_t, N> value{};
    bool an_argument_needs_its_own_check = false;
};

template <std::size_t N> struct layout_is_recorded {
    bits_of_a_layout<N> found{};
    template <class T, std::size_t At> constexpr bool operator()(std::type_identity<T>, place_at<At>) noexcept
    {
        std::get<At>(found.bits) = mask_of_the_head_of<T>();
        std::get<At>(found.value) = head_of<T>();
        if constexpr (schema_signed<type_on_the_wire_t<T>>)
            std::get<At + rfc8949::size_of_initial_byte>(found.bits) = bit_of_the_sign;
        return true;
    }
    template <std::array Heads, std::size_t At>
    constexpr bool operator()(heads_on_the_wire<Heads>, place_at<At>) noexcept
    {
        std::ranges::fill(std::span{found.bits}.template subspan<At, Heads.size()>(), every_bit);
        std::ranges::transform(Heads, std::span{found.value}.template subspan<At, Heads.size()>().begin(),
                               cast_to<std::uint8_t>);
        return true;
    }
    template <class What, std::size_t At> constexpr bool operator()(What, place_at<At>) noexcept
    {
        found.an_argument_needs_its_own_check = true;
        return true;
    }
};

template <class T, std::size_t N>
inline constexpr bits_of_a_layout<N> bits_of_the_layout_of = [] {
    layout_is_recorded<N> recorded{};
    visit_the_layout<T, 0>(recorded);
    return recorded.found;
}();

inline constexpr std::size_t bytes_of_a_compared_word = sizeof(std::uint64_t);
inline constexpr std::size_t least_size_of_a_layout_that_is_compared_in_words = 12;
inline constexpr std::size_t largest_size_of_a_layout_that_is_compared_in_words = 16000;

template <std::size_t N, std::size_t W>
inline constexpr std::size_t place_of_the_compared_word =
    std::min(W * bytes_of_a_compared_word, N - bytes_of_a_compared_word);

template <std::size_t At, byte B, std::size_t N>
constexpr std::uint64_t word_at(std::span<const B, N> all) noexcept
{
    std::array<B, bytes_of_a_compared_word> bytes{};
    std::ranges::copy(part<At, bytes_of_a_compared_word>(all), bytes.begin());
    return std::bit_cast<std::uint64_t>(bytes);
}

template <class T, byte B, std::size_t N>
constexpr bool the_layout_is_the_one_of(std::span<const B, N> all) noexcept
{
    if constexpr (N >= least_size_of_a_layout_that_is_compared_in_words &&
                  N <= largest_size_of_a_layout_that_is_compared_in_words) {
        constexpr const bits_of_a_layout<N> &table = bits_of_the_layout_of<T, N>;
        const std::uint64_t differing = [&]<std::size_t... W>(std::index_sequence<W...>) {
            return (((word_at<place_of_the_compared_word<N, W>>(all) &
                      word_at<place_of_the_compared_word<N, W>>(std::span{table.bits})) ^
                     word_at<place_of_the_compared_word<N, W>>(std::span{table.value})) |
                    ...);
        }(std::make_index_sequence<(N + bytes_of_a_compared_word - 1) / bytes_of_a_compared_word>{});
        if constexpr (table.an_argument_needs_its_own_check) {
            arguments_are_held_against_their_types<B, N> arguments{all};
            return differing == 0 && visit_the_layout<T, 0>(arguments);
        } else {
            return differing == 0;
        }
    } else {
        heads_are_compared<B, N> heads{all};
        arguments_are_held_against_their_types<B, N> arguments{all};
        return visit_the_layout<T, 0>(heads) && visit_the_layout<T, 0>(arguments);
    }
}

template <byte B>
constexpr std::size_t place_in(std::span<const B> encoded,
                               std::type_identity_t<std::span<const B>> item) noexcept
{
    return static_cast<std::size_t>(std::ranges::distance(encoded.begin(), item.begin()));
}

template <bool types_are_checked, class T, byte B, std::size_t N, class Report>
constexpr bool the_fixed_part_has_the_layout_or_report(std::span<const B, N> all, std::span<const B> encoded,
                                                       Report &report) noexcept
{
    if constexpr (types_are_checked) {
        if (!the_layout_is_the_one_of<T>(all)) [[unlikely]] {
            if constexpr (Report::is_wanted) {
                const decode_result inside = find_the_error_of_the_layout<T>(all);
                report(inside.ec, place_in(encoded, all) + inside.offset);
            }
            return false;
        }
    }
    return true;
}

template <bool types_are_checked, class T, byte B, std::size_t N, class Report>
constexpr bool load_the_fixed_part(std::span<const B, N> all, T &value, std::span<const B> encoded,
                                   Report &report) noexcept
{
    if (!the_fixed_part_has_the_layout_or_report<types_are_checked, T>(all, encoded, report)) [[unlikely]]
        return false;
    load<T, 0>(all, value);
    return true;
}

template <bool types_are_checked, std::array Heads, std::size_t Size, byte B>
constexpr bool starts_with_the_heads(std::span<const B> part) noexcept
{
    if constexpr (types_are_checked)
        return heads_are_compared<B, Size>{part.template first<Size>()}(heads_on_the_wire<Heads>{},
                                                                        place_at<0>{});
    else
        return true;
}

template <bool types_are_checked, std::array Heads, std::size_t Size, byte B, class Report>
constexpr front_and_rest<B> split_at_the_part_that_starts_with_the_heads_or_report(cursor<B> at,
                                                                                   std::span<const B> encoded,
                                                                                   Report &report) noexcept
{
    const std::size_t place = place_in(encoded, at);
    front_and_rest<B> part = split_at_or_report_the_end(std::move(at), Size, encoded, report);
    if (!part.rest()) [[unlikely]]
        return {};
    if (!starts_with_the_heads<types_are_checked, Heads, Size>(part.front())) [[unlikely]] {
        report(errc::incorrect_type, place);
        return {};
    }
    return part;
}

template <bool types_are_checked, std::array Heads, byte B, class Report>
constexpr cursor<B> pass_the_heads_or_report(cursor<B> at, std::span<const B> encoded,
                                             Report &report) noexcept
{
    return split_at_the_part_that_starts_with_the_heads_or_report<types_are_checked, Heads, Heads.size()>(
               std::move(at), encoded, report)
        .rest();
}

template <major_type Major>
inline constexpr std::uint8_t initial_byte_before_a_count_of_four_bytes =
    to_uint8(head_in_native_width(Major, std::uint32_t{0}).front());

template <class T>
inline constexpr major_type major_type_of_the_container =
    typed_vector<T> ? major_type::byte_string : (map<T> ? major_type::map : major_type::array);

inline constexpr auto head_of_an_array_of_two = head_on_the_wire<major_type::array, 2>;
inline constexpr std::size_t size_before_the_jump_table = head_of_an_array_of_two.size() + size_of_an_offset;

template <bool types_are_checked, major_type Major, byte B, class Report>
constexpr cursor<B> read_a_count_of_four_bytes(cursor<B> at, std::uint32_t &count, std::span<const B> encoded,
                                               Report &report) noexcept
{
    const std::size_t place = place_in(encoded, at);
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size_of_an_offset, encoded, report);
    if (!item.rest()) [[unlikely]]
        return {};
    const std::span<const B, size_of_an_offset> all = item.front().template first<size_of_an_offset>();
    if constexpr (types_are_checked) {
        if (byte_at<0>(all) != initial_byte_before_a_count_of_four_bytes<Major>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    count = argument_after_the_head_at<std::uint32_t, 0>(all);
    return item.rest();
}

template <bool types_are_checked, major_type Major, std::size_t SizeOfOne, byte B, class Report>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B>
split_at_the_counted_items_or_report(cursor<B> at, std::uint32_t &count, std::span<const B> encoded,
                                     Report &report) noexcept
{
    cursor<B> after_the_head =
        read_a_count_of_four_bytes<types_are_checked, Major>(std::move(at), count, encoded, report);
    if (!after_the_head) [[unlikely]]
        return {};
    return split_at_the_items_or_report_the_end(std::move(after_the_head), count, SizeOfOne, encoded, report);
}

template <bool types_are_checked, class T, byte B, class Report>
CBOR_ALWAYS_INLINE constexpr front_and_rest<B> read_the_jump_table_of(cursor<B> at, std::uint32_t &count,
                                                                      std::span<const B> encoded,
                                                                      Report &report) noexcept
{
    cursor<B> next =
        pass_the_heads_or_report<types_are_checked, head_of_an_array_of_two>(std::move(at), encoded, report);
    if (!next) [[unlikely]]
        return {};
    front_and_rest<B> table =
        split_at_the_counted_items_or_report<types_are_checked, major_type::array, size_of_an_offset>(
            std::move(next), count, encoded, report);
    if (!table.rest()) [[unlikely]]
        return {};
    next = table.rest();
    if constexpr (schema_set<T>) {
        next = pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(next), encoded, report);
        if (!next) [[unlikely]]
            return {};
    }
    const std::size_t place = place_in(encoded, next);
    std::uint32_t count_of_the_items = 0;
    next = read_a_count_of_four_bytes<types_are_checked, major_type_of_the_container<T>>(
        std::move(next), count_of_the_items, encoded, report);
    if (!next) [[unlikely]]
        return {};
    if constexpr (types_are_checked) {
        if (count_of_the_items != count) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    return {table.front(), next};
}

template <bool types_are_checked, byte B, class Report>
constexpr bool the_entry_names_the_start_or_report(std::span<const B, size_of_an_offset> entry,
                                                   std::size_t start, std::span<const B> encoded,
                                                   Report &report) noexcept
{
    const bool has_the_head = !types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>();
    if (!has_the_head || argument_after_the_head_at<std::uint32_t, 0>(entry) != start) [[unlikely]] {
        report(errc::incorrect_type, place_in(encoded, entry));
        return false;
    }
    return true;
}

template <bool types_are_checked, byte B, class Report, class F>
constexpr cursor<B> read_each_item_of_the_jump_table(std::span<const B> table, cursor<B> next,
                                                     std::size_t remaining_at_the_start,
                                                     std::span<const B> encoded, Report &report, F read_one)
{
    for (const auto bytes : chunk<size_of_an_offset>(table)) {
        if (!the_entry_names_the_start_or_report<types_are_checked>(
                std::span<const B>{bytes}.template first<size_of_an_offset>(),
                remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
            return {};
        next = read_one(std::move(next));
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <bool types_are_checked, byte B, class T, class Report>
    requires has_a_fixed_size<T>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!item.rest() || !load_the_fixed_part<types_are_checked>(item.front().template first<size>(), value,
                                                                encoded, report)) [[unlikely]]
        return {};
    return item.rest();
}

#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
template <bool types_are_checked, byte B, class T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, filled_in_one_piece<T> &value, std::span<const B> encoded,
                                Report &report) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!item.rest() || !the_fixed_part_has_the_layout_or_report<types_are_checked, T>(
                            item.front().template first<size>(), encoded, report)) [[unlikely]]
        return {};
    load_in_one_piece<T, 0>(item.front().template first<size>(), value.item);
    return item.rest();
}
#endif

template <bool types_are_checked, byte B, string T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    std::uint32_t length = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type_of<T>, size_of_an_element<T>()>(
            std::move(at), length, encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
#if defined(WITH_UTF8CHECKS)
    if constexpr (types_are_checked && is_a_checked_text_string<T>) {
        if (!is_valid_utf8(content.front())) [[unlikely]] {
            report(errc::invalid_utf8, place_in(encoded, content.front()) - size_of_an_offset);
            return {};
        }
    }
#endif
    assign_string(value, content.front());
    return content.rest();
}

template <bool types_are_checked, byte B, class T, class Report>
    requires(is_a_vector<T> || is_a_deque_or_a_list<T>) && has_a_fixed_size<std::ranges::range_value_t<T>> &&
            (!std::same_as<std::ranges::range_value_t<T>, std::byte>) &&
            (!element_of_a_typed_array<std::ranges::range_value_t<T>>)
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_an_element<T>();
    std::uint32_t count = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type::array, size>(std::move(at), count,
                                                                                         encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
    value.resize(count);
    const auto each_is_loaded = [&](auto &&elements, std::span<const B> bytes_of_the_elements) {
        return every_element_passes_with_its_bytes<size>(
            elements, bytes_of_the_elements,
            [&](std::ranges::range_value_t<T> &element, std::span<const B, size> bytes) {
                return load_the_fixed_part<types_are_checked>(bytes, element, encoded, report);
            });
    };
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
    if constexpr (is_a_vector<T> && element_of_a_byte_shuffle<std::ranges::range_value_t<T>>) {
        if !consteval {
            if (count >= least_count_of_elements_of_a_byte_shuffle) {
                const std::size_t count_of_the_loaded = load_the_first_elements<types_are_checked>(
                    std::span<std::ranges::range_value_t<T>>{value}, std::as_bytes(content.front()));
                return each_is_loaded(
                           std::span<std::ranges::range_value_t<T>>{value}.subspan(count_of_the_loaded),
                           content.front().subspan(count_of_the_loaded * size))
                           ? content.rest()
                           : cursor<B>{};
            }
        }
    }
#endif
    return each_is_loaded(value, content.front()) ? content.rest() : cursor<B>{};
}

template <bool types_are_checked, byte B, class T, class Report>
    requires typed_vector<T> && (!is_a_span_of_const<T>)
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using E = typename T::value_type;
    const std::size_t place = place_in(encoded, at);
    cursor<B> after_the_tag =
        pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(at), encoded, report);
    if (!after_the_tag) [[unlikely]]
        return {};
    std::uint32_t length = 0;
    front_and_rest<B> content =
        split_at_the_counted_items_or_report<types_are_checked, major_type::byte_string, sizeof(std::byte)>(
            std::move(after_the_tag), length, encoded, report);
    if (!content.rest()) [[unlikely]]
        return {};
    const std::uint32_t count = length >> shift_of_a_typed_array<E>;
    if constexpr (types_are_checked) {
        if (!the_bytes_hold_whole_elements<E>(length)) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    if constexpr (is_a_vector<T>) {
        value.resize(count);
        copy_the_elements_from(content.front(), std::span<E>{value});
    } else if constexpr (!std::ranges::random_access_range<T>) {
        value.resize(count);
        fill_each_element_from_little_endian(content.front(), value);
    } else {
        value.clear();
        std::array<E, count_of_elements_in_a_block_of_a_typed_array> block;
        const std::span<const B> of_whole_elements =
            content.front().first(saturating_mul(std::size_t{count}, sizeof(E)));
        for (auto bytes_of_a_block :
             chunk<count_of_elements_in_a_block_of_a_typed_array * sizeof(E)>(of_whole_elements)) {
            const std::span<E> elements_of_the_block =
                std::span<E>{block}.first(bytes_of_a_block.size() / sizeof(E));
            copy_the_elements_from(std::span<const B>{bytes_of_a_block}, elements_of_the_block);
            value.append_range(elements_of_the_block);
        }
    }
    return content.rest();
}

template <bool types_are_checked, byte B, class T, class Report>
    requires is_a_span_of_const<T> && (!byte_string<T>)
constexpr cursor<B> read_schema(cursor<B>, T &, std::span<const B>, Report &)
{
    static_assert(
        false, "cbor: a std::span of elements is written and is not read: the bytes of a typed array are not "
               "aligned and an array of items has no storage; read into a std::vector");
    return {};
}

template <bool types_are_checked, byte B, sequence_of_dynamic_elements T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    const std::size_t remaining_at_the_start = at.remaining();
    const std::size_t place = place_in(encoded, at);
    std::uint32_t count = 0;
    const front_and_rest<B> table =
        read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
    if (!table.rest()) [[unlikely]]
        return {};
    if constexpr (!is_a_std_array<T>) {
        if (the_count_is_more_than_the_bytes_hold(
                count, least_size_of_a_dynamic_element<std::ranges::range_value_t<T>>(),
                table.rest().remaining())) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        value.resize(count);
    } else {
        if (count != std::tuple_size_v<T>) [[unlikely]] {
            report(errc::incorrect_type, place);
            return {};
        }
    }
    return read_each_item_of_the_jump_table<types_are_checked>(
        table.front(), table.rest(), remaining_at_the_start, encoded, report,
        [&, element = value.begin()](cursor<B> next) mutable {
            auto &one = *element;
            std::ranges::advance(element, 1);
            return read_schema<types_are_checked>(std::move(next), one, encoded, report);
        });
}

template <bool types_are_checked, byte B, class T, tag_of_the_type Tag, class Report>
    requires(!has_a_fixed_size<T>)
constexpr cursor<B> read_schema(cursor<B> at, basic_tagged_item<T, Tag> &value, std::span<const B> encoded,
                                Report &report)
{
    cursor<B> content = pass_the_heads_or_report<types_are_checked, tag_head_of<basic_tagged_item<T, Tag>>>(
        std::move(at), encoded, report);
    if (!content) [[unlikely]]
        return {};
    return read_schema<types_are_checked>(std::move(content), value.content, encoded, report);
}

template <bool types_are_checked, byte B, class T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::optional<T> &value, std::span<const B> encoded,
                                Report &report)
{
    if (at.starts_with(initial_byte_of_null)) {
        value.reset();
        return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
    }
    return read_schema<types_are_checked>(std::move(at), value.emplace(), encoded, report);
}

template <class T> inline constexpr bool is_a_variant_selected_by_its_tags = false;
template <class... Ts>
inline constexpr bool is_a_variant_selected_by_its_tags<std::variant<Ts...>> =
    ((structure<Ts> || is_a_tagged_item<Ts>) && ...);

template <class... Ts> constexpr bool the_tags_of_the_alternatives_differ() noexcept
{
    return each_stands_once(std::array<std::uint64_t, sizeof...(Ts)>{tag_number_of<Ts>()...});
}

template <class... Ts>
inline constexpr std::size_t size_of_the_longest_tag_head = std::max({tag_head_of<Ts>.size()...});

template <class T, byte B> constexpr std::size_t alternative_of_the_tag_head(cursor<B> item) noexcept
{
    std::size_t selected = std::variant_size_v<T>;
    const auto compare_the_head = [&]<std::size_t I>(std::in_place_index_t<I>) {
        no_report quiet;
        if (pass_the_heads_or_report<true, tag_head_of<std::variant_alternative_t<I, T>>>(
                item, item.remaining_bytes(), quiet))
            selected = I;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (compare_the_head(std::in_place_index<I>), ...);
    }(std::make_index_sequence<std::variant_size_v<T>>{});
    return selected;
}

inline constexpr std::size_t size_of_the_heads_of_a_variant =
    rfc8949::size_of_initial_byte + rfc8949::size_of_initial_byte + sizeof(std::uint8_t);
inline constexpr std::size_t place_of_the_index_of_a_variant = rfc8949::size_of_initial_byte;

template <bool types_are_checked, byte B, class... Ts, class Report, class F>
constexpr cursor<B> read_the_selected_alternative(std::type_identity<std::variant<Ts...>>, cursor<B> at,
                                                  std::span<const B> encoded, Report &report,
                                                  const F &read_alternative)
{
    const std::size_t place = place_in(encoded, at);
    if constexpr (is_a_variant_selected_by_its_tags<std::variant<Ts...>>) {
        static_assert(the_tags_of_the_alternatives_differ<Ts...>(),
                      "cbor: the tag selects the alternative of a std::variant, so no two alternatives have "
                      "one tag number");
        const std::size_t selected = alternative_of_the_tag_head<std::variant<Ts...>>(at);
        if (selected == sizeof...(Ts)) [[unlikely]] {
            if (at.remaining() < size_of_the_longest_tag_head<Ts...>)
                report(errc::unexpected_end, encoded.size());
            else
                report(errc::incorrect_type, place);
            return {};
        }
        return call_at_the_index<cursor<B>>(selected, std::index_sequence_for<Ts...>{}, read_alternative, at);
    } else {
        front_and_rest<B> heads =
            split_at_or_report_the_end(std::move(at), size_of_the_heads_of_a_variant, encoded, report);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::span<const B, size_of_the_heads_of_a_variant> all =
            heads.front().template first<size_of_the_heads_of_a_variant>();
        if constexpr (types_are_checked) {
            const heads_are_compared<B, size_of_the_heads_of_a_variant> heads_are{all};
            if (!heads_are(heads_on_the_wire<head_of_an_array_of_two>{}, place_at<0>{}) ||
                !heads_are(std::type_identity<std::uint8_t>{}, place_at<place_of_the_index_of_a_variant>{}))
                [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        const std::size_t index =
            argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(all);
        if (index >= sizeof...(Ts)) [[unlikely]] {
            report(errc::result_out_of_range, place + place_of_the_index_of_a_variant);
            return {};
        }
        return call_at_the_index<cursor<B>>(index, std::index_sequence_for<Ts...>{}, read_alternative,
                                            heads.rest());
    }
}

template <bool types_are_checked, byte B, class... Ts, class Report>
constexpr cursor<B> read_schema(cursor<B> at, std::variant<Ts...> &value, std::span<const B> encoded,
                                Report &report)
{
    return read_the_selected_alternative<types_are_checked>(
        std::type_identity<std::variant<Ts...>>{}, std::move(at), encoded, report,
        [&]<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
            if constexpr (is_a_variant_selected_by_its_tags<std::variant<Ts...>>)
                return read_schema<types_are_checked>(std::move(item), alternative_to_fill<I>(value), encoded,
                                                      report);
            else
                return read_schema<types_are_checked>(std::move(item), value.template emplace<I>(), encoded,
                                                      report);
        });
}

template <bool types_are_checked, byte B, schema_set T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using element_type = typename T::key_type;
    value.clear();
    std::uint32_t count = 0;
    if constexpr (set_of_fixed_elements<T>) {
        constexpr std::size_t size = size_of_an_element<T>();
        cursor<B> after_the_tag =
            pass_the_heads_or_report<types_are_checked, tag_head_of<T>>(std::move(at), encoded, report);
        if (!after_the_tag) [[unlikely]]
            return {};
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<types_are_checked, major_type::array, size>(
                std::move(after_the_tag), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        for (const auto bytes : chunk<size>(content.front())) {
            const auto of_the_element = std::span<const B>{bytes}.template first<size>();
            element_type element{};
            if (!load_the_fixed_part<types_are_checked>(of_the_element, element, encoded, report) ||
                !the_key_is_new_or_report(value.insert(std::move(element)).second,
                                          place_in(encoded, of_the_element), report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const std::size_t remaining_at_the_start = at.remaining();
        const front_and_rest<B> table =
            read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        return read_each_item_of_the_jump_table<types_are_checked>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report,
            [&](cursor<B> next) -> cursor<B> {
                const std::size_t place_of_the_element = place_in(encoded, next);
                auto element = value_with_the_allocator_of<element_type>(value);
                next = read_schema<types_are_checked>(std::move(next), element, encoded, report);
                if (!next || !the_key_is_new_or_report(value.insert(std::move(element)).second,
                                                       place_of_the_element, report)) [[unlikely]]
                    return {};
                return next;
            });
    }
}

template <bool types_are_checked, byte B, map T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    using key_type = typename T::key_type;
    using mapped_type = typename T::mapped_type;
    value.clear();
    std::uint32_t count = 0;
    if constexpr (map_of_fixed_pairs<T>) {
        constexpr std::size_t size_of_a_pair = size_of_an_element<T>();
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<types_are_checked, major_type::map, size_of_a_pair>(
                std::move(at), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        for (const auto bytes : chunk<size_of_a_pair>(content.front())) {
            const auto pair = std::span<const B>{bytes}.template first<size_of_a_pair>();
            key_type key{};
            if (!load_the_fixed_part<types_are_checked>(pair.template first<encoded_size_of<key_type>()>(),
                                                        key, encoded, report)) [[unlikely]]
                return {};
            const auto [position, is_new] = value.try_emplace(std::move(key));
            if (!the_key_is_new_or_report(is_new, place_in(encoded, pair), report) ||
                !load_the_fixed_part<types_are_checked>(pair.template last<encoded_size_of<mapped_type>()>(),
                                                        position->second, encoded, report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const std::size_t remaining_at_the_start = at.remaining();
        const front_and_rest<B> table =
            read_the_jump_table_of<types_are_checked, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        return read_each_item_of_the_jump_table<types_are_checked>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report,
            [&](cursor<B> next) -> cursor<B> {
                const std::size_t place_of_the_key = place_in(encoded, next);
                auto key = value_with_the_allocator_of<key_type>(value);
                next = read_schema<types_are_checked>(std::move(next), key, encoded, report);
                if (!next) [[unlikely]]
                    return {};
                const auto [position, is_new] = value.try_emplace(std::move(key));
                if (!the_key_is_new_or_report(is_new, place_of_the_key, report)) [[unlikely]]
                    return {};
                return read_schema<types_are_checked>(std::move(next), position->second, encoded, report);
            });
    }
}

template <bool types_are_checked, byte B, tuple_in_order T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    cursor<B> next = pass_the_heads_or_report<types_are_checked, heads_of<T>>(std::move(at), encoded, report);
    if (!next) [[unlikely]]
        return {};
    const auto the_element_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
        return bool{next};
    };
    const bool every_element_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_element_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_element_is_read) [[unlikely]]
        return {};
    return next;
}

template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T, class Report>
constexpr cursor<B> read_schema(cursor<B> at, T &value, std::span<const B> encoded, Report &report)
{
    constexpr std::size_t size = size_of_the_fixed_part<T>();
    const std::size_t remaining_at_the_start = at.remaining();
    front_and_rest<B> fixed = split_at_or_report_the_end(std::move(at), size, encoded, report);
    if (!fixed.rest()) [[unlikely]]
        return {};
    const std::span<const B, size> all = fixed.front().template first<size>();
    if (!load_the_fixed_part<types_are_checked>(all, value, encoded, report)) [[unlikely]]
        return {};
    cursor<B> next = fixed.rest();
    const auto the_member_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (has_a_fixed_size<type_of_member<I, T>>) {
            return true;
        } else {
            if (!the_entry_names_the_start_or_report<false>(
                    part<offset_of_the_member<T, I>(), size_of_an_offset>(all),
                    remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
                return false;
            next = read_schema<types_are_checked>(std::move(next), member<I>(value), encoded, report);
            return bool{next};
        }
    };
    const bool every_member_is_read = [&]<std::size_t... I>(std::index_sequence<I...>) {
        return (the_member_is_read(std::in_place_index<I>) && ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    if (!every_member_is_read) [[unlikely]]
        return {};
    return next;
}

template <bool types_are_checked, byte B, schema_struct_of_fixed_size T>
constexpr decode_result decode_the_item_of_fixed_size(std::span<const B> bytes, T &value) noexcept
{
    constexpr std::size_t size = encoded_size_of<T>();
    front_and_rest<B> item = split_at(start_at(bytes), size);
    if (!item.rest()) [[unlikely]] {
        value = T{};
        return {bytes.size(), errc::unexpected_end};
    }
    const std::span<const B, size> all = item.front().template first<size>();
    if (types_are_checked && !the_layout_is_the_one_of<T>(all)) [[unlikely]] {
        value = T{};
        return find_the_error_of_the_layout<T>(all);
    }
    load<T, 0>(all, value);
    return {size, errc{}};
}

template <bool types_are_checked, byte B, schema_struct_of_dynamic_size T>
constexpr decode_result decode_schema_from(std::span<const B> bytes, T &value)
{
    no_report quiet;
    const cursor<B> end = read_schema<types_are_checked>(start_at(bytes), value, bytes, quiet);
    if (!end) [[unlikely]] {
        value = T{};
        report_of_the_error report;
        std::ignore = read_schema<types_are_checked>(start_at(bytes), value, bytes, report);
        value = T{};
        return report.found;
    }
    return {place_in(bytes, end), errc{}};
}

template <class T>
concept container_of_elements_of_one_size =
    string<T> || map_of_fixed_pairs<T> || set_of_fixed_elements<T> ||
    (is_a_sequence_of_any_count<T> && has_a_fixed_size<std::ranges::range_value_t<T>>);

template <class T>
inline constexpr std::size_t size_of_the_heads_before_the_elements =
    tag_head_of<T>.size() + size_of_an_offset;

template <class T>
    requires(!container_of_elements_of_one_size<T>)
constexpr std::uint64_t size_before_the_first_element_of(const T &value) noexcept
{
    return saturating_add(
        std::uint64_t{size_before_the_jump_table + size_of_the_heads_before_the_elements<T>},
        saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_offset}));
}

template <class T>
inline constexpr auto heads_up_to_the_count_of = [] {
    constexpr std::array initial_byte{
        head_in_native_width(major_type_of_the_container<T>, std::uint32_t{0}).front()};
    if constexpr (container_of_elements_of_one_size<T>)
        return concatenation_of(tag_head_of<T>, initial_byte);
    else
        return concatenation_of(head_of_an_array_of_two, initial_byte);
}();

template <class T> constexpr std::uint64_t size_of_the_encoding(const T &value) noexcept;

template <class T>
constexpr std::uint64_t size_of_the_element_in(const std::ranges::range_value_t<T> &element) noexcept
{
    if constexpr (map<T>)
        return saturating_add(size_of_the_encoding(element.first), size_of_the_encoding(element.second));
    else
        return size_of_the_encoding(element);
}

template <class T> constexpr std::uint64_t size_of_the_encoding(const T &value) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return encoded_size_of<T>();
    } else if constexpr (is_a_tagged_item<T>) {
        return saturating_add(std::uint64_t{tag_head_of<T>.size()}, size_of_the_encoding(value.content));
    } else if constexpr (tuple_in_order<T>) {
        std::uint64_t sum = heads_of<T>.size();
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
        const auto of_the_alternative = call_at_the_index<std::uint64_t>(
            value.index(), std::make_index_sequence<std::variant_size_v<T>>{},
            [&]<std::size_t I>(std::in_place_index_t<I>) {
                return size_of_the_encoding(*std::get_if<I>(&value));
            });
        if constexpr (is_a_variant_selected_by_its_tags<T>)
            return of_the_alternative;
        else
            return saturating_add(std::uint64_t{size_of_the_heads_of_a_variant}, of_the_alternative);
    } else if constexpr (container_of_elements_of_one_size<T>) {
        return saturating_add(
            std::uint64_t{size_of_the_heads_before_the_elements<T>},
            saturating_mul(std::uint64_t{value.size()}, std::uint64_t{size_of_an_element<T>()}));
    } else {
        return std::ranges::fold_left(value, size_before_the_first_element_of(value),
                                      [](std::uint64_t sum, const auto &element) {
                                          return saturating_add(sum, size_of_the_element_in<T>(element));
                                      });
    }
}

template <class S>
concept sink_that_gives_room = requires(S &sink, std::size_t count) {
    { sink.room_for(count) } -> std::same_as<std::span<std::byte>>;
};

template <class S, unsigned_integer T>
constexpr void put_the_head_in_native_width_into(S &sink, major_type major, T argument)
{
    constexpr std::size_t size = rfc8949::size_of_initial_byte + sizeof(T);
    if constexpr (sink_that_gives_room<S>) {
        const std::span<std::byte> room = sink.room_for(size);
        if (room.size() == size) [[likely]]
            put_the_head_in_native_width(room.template first<size>(), major, argument);
    } else {
        sink.put(head_in_native_width(major, argument));
    }
}

template <class S, class T> constexpr void put_schema(S &sink, const T &value)
{
    if constexpr (has_a_fixed_size<T>) {
        constexpr std::size_t size = encoded_size_of<T>();
        if constexpr (sink_that_gives_room<S>) {
            const std::span<std::byte> room = sink.room_for(size);
            if (room.size() == size) [[likely]]
                store<T, 0>(room.template first<size>(), value);
        } else {
            sink.put(encoded(value));
        }
    } else if constexpr (string<T>) {
#if defined(WITH_UTF8CHECKS)
        if constexpr (is_a_checked_text_string<T>) {
            if (!is_valid_utf8(value)) [[unlikely]]
                sink.has_invalid_utf8 = true;
        }
#endif
        put_the_head_in_native_width_into(sink, major_type_of<T>,
                                          saturating_cast<std::uint32_t>(value.size()));
        sink.put(value);
    } else if constexpr (is_a_tagged_item<T>) {
        sink.put(tag_head_of<T>);
        put_schema(sink, value.content);
    } else if constexpr (tuple_in_order<T>) {
        sink.put(heads_of<T>);
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (put_schema(sink, member<I>(value)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        const auto store_the_fixed_part = [&](std::span<std::byte, size> fixed) {
            store<T, 0>(fixed, value);
            std::uint64_t offset = size;
            const auto store_the_entry = [&]<std::size_t I>(std::in_place_index_t<I>) {
                if constexpr (!has_a_fixed_size<type_of_member<I, T>>) {
                    put_the_head_in_native_width(
                        fixed.template subspan<offset_of_the_member<T, I>(), size_of_an_offset>(),
                        major_type::unsigned_integer, saturating_cast<std::uint32_t>(offset));
                    offset = saturating_add(offset, size_of_the_encoding(member<I>(value)));
                }
            };
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (store_the_entry(std::in_place_index<I>), ...);
            }(std::make_index_sequence<count_of_members<T>>{});
        };
        const auto put_the_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (!has_a_fixed_size<type_of_member<I, T>>)
                put_schema(sink, member<I>(value));
        };
        std::span<std::byte> room;
        if constexpr (sink_that_gives_room<S>)
            room = sink.room_for(size);
        if (room.size() == size) [[likely]] {
            store_the_fixed_part(room.template first<size>());
        } else {
            std::array<std::byte, size> fixed{};
            store_the_fixed_part(std::span{fixed});
            sink.put(fixed);
        }
        [&]<std::size_t... I>(std::index_sequence<I...>) {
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
            sink.put(head_of_an_array_of_two);
            put_the_head_in_native_width_into(sink, major_type::unsigned_integer,
                                              saturating_cast<std::uint8_t>(value.index()));
        }
        call_at_the_index(
            value.index(), std::make_index_sequence<std::variant_size_v<T>>{},
            [&]<std::size_t I>(std::in_place_index_t<I>) { put_schema(sink, *std::get_if<I>(&value)); });
    } else if constexpr (typed_vector<T>) {
        using E = typename T::value_type;
        sink.put(tag_head_of<T>);
        put_the_head_in_native_width_into(sink, major_type::byte_string,
                                          saturating_cast<std::uint32_t>(saturating_mul(
                                              std::uint64_t{value.size()}, std::uint64_t{sizeof(E)})));
        if constexpr (!is_a_deque_or_a_list<T>) {
            put_the_elements(sink, std::span<const E>{value});
        } else if constexpr (!std::ranges::random_access_range<T>) {
            put_each_element_in_little_endian(sink, value);
        } else {
            std::array<E, count_of_elements_in_a_block_of_a_typed_array> block;
            for (auto elements_of_a_block : chunk<count_of_elements_in_a_block_of_a_typed_array>(value)) {
                const auto end_of_the_copied = std::ranges::copy(elements_of_a_block, block.begin()).out;
                const auto count_of_the_copied =
                    static_cast<std::size_t>(std::ranges::distance(block.begin(), end_of_the_copied));
                put_the_elements(sink, std::span<const E>{block}.first(count_of_the_copied));
            }
        }
    } else {
        const std::uint32_t count = saturating_cast<std::uint32_t>(value.size());
        if constexpr (!container_of_elements_of_one_size<T>) {
            sink.put(head_of_an_array_of_two);
            put_the_head_in_native_width_into(sink, major_type::array, count);
            std::uint64_t offset = size_before_the_first_element_of(value);
            for (const auto &element : value) {
                put_the_head_in_native_width_into(sink, major_type::unsigned_integer,
                                                  saturating_cast<std::uint32_t>(offset));
                offset = saturating_add(offset, size_of_the_element_in<T>(element));
            }
        }
        if constexpr (schema_set<T>)
            sink.put(tag_head_of<T>);
        put_the_head_in_native_width_into(sink, major_type_of_the_container<T>, count);
        if constexpr (map<T>) {
            for (const auto &[key, mapped] : value) {
                put_schema(sink, key);
                put_schema(sink, mapped);
            }
        } else if constexpr (is_a_sequence_of_any_count<T> && container_of_elements_of_one_size<T> &&
                             sink_that_gives_room<S>) {
            using E = std::ranges::range_value_t<T>;
            constexpr std::size_t size_of_one = size_of_an_element<T>();
            const std::span<std::byte> room = sink.room_for(saturating_mul(value.size(), size_of_one));
            const auto store_each = [](std::span<std::byte> rest, const auto &elements) {
                for (const E &element : elements) {
                    if (rest.size() < size_of_one) [[unlikely]]
                        return;
                    store<E, 0>(rest.template first<size_of_one>(), element);
                    rest = rest.subspan(size_of_one);
                }
            };
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
            if constexpr (std::ranges::contiguous_range<T> && element_of_a_byte_shuffle<E>) {
                if !consteval {
                    if (value.size() >= least_count_of_elements_of_a_byte_shuffle) {
                        const std::size_t count_of_the_shuffled =
                            shuffle_the_first_elements(room, std::span<const E>{value});
                        store_each(room.subspan(count_of_the_shuffled * size_of_one),
                                   std::span<const E>{value}.subspan(count_of_the_shuffled));
                        return;
                    }
                }
            }
#endif
            store_each(room, value);
        } else {
            for (const auto &element : value)
                put_schema(sink, element);
        }
    }
}

template <byte B>
constexpr std::span<const B> bytes_from(std::span<const B> item, std::uint64_t offset) noexcept
{
    return split_at(start_at(item), offset).rest().remaining_bytes();
}

template <std::size_t SizeOfTheHeads, std::size_t SizeOfOne>
constexpr std::uint64_t place_of_the_element(std::uint64_t count_before) noexcept
{
    constexpr std::size_t greatest_size = std::size_t{1} << 31U;
    static_assert(SizeOfTheHeads < greatest_size && SizeOfOne < greatest_size);
    return std::uint64_t{SizeOfTheHeads} + count_before * std::uint64_t{SizeOfOne};
}

template <class T, byte B> constexpr cursor<B> skip_schema(cursor<B> at) noexcept
{
    if constexpr (has_a_fixed_size<T>) {
        return split_at(std::move(at), encoded_size_of<T>()).rest();
    } else if constexpr (is_a_tagged_item<T>) {
        return skip_schema<content_of_t<T>>(split_at(std::move(at), tag_head_of<T>.size()).rest());
    } else if constexpr (is_an_optional<T>) {
        if (at.starts_with(initial_byte_of_null))
            return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
        return skip_schema<typename T::value_type>(std::move(at));
    } else if constexpr (is_a_variant<T>) {
        std::size_t index = 0;
        if constexpr (is_a_variant_selected_by_its_tags<T>) {
            index = alternative_of_the_tag_head<T>(at);
        } else {
            front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads_of_a_variant);
            if (!heads.rest()) [[unlikely]]
                return {};
            index = argument_after_the_head_at<std::uint8_t, place_of_the_index_of_a_variant>(
                heads.front().template first<size_of_the_heads_of_a_variant>());
            at = heads.rest();
        }
        return call_at_the_index<cursor<B>>(
            index, std::make_index_sequence<std::variant_size_v<T>>{},
            []<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
                return skip_schema<std::variant_alternative_t<I, T>>(std::move(item));
            },
            at);
    } else if constexpr (tuple_in_order<T>) {
        cursor<B> next = split_at(std::move(at), heads_of<T>.size()).rest();
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((next = skip_schema<type_of_member<I, T>>(std::move(next))), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return next;
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        const std::span<const B> item = at.remaining_bytes();
        front_and_rest<B> fixed = split_at(std::move(at), size);
        if (!fixed.rest()) [[unlikely]]
            return {};
        const std::span<const B, size> all = fixed.front().template first<size>();
        cursor<B> end = fixed.rest();
        const auto pass_the_last_dynamic_member = [&]<std::size_t I>(std::in_place_index_t<I>) {
            constexpr bool is_the_last =
                !has_a_fixed_size<type_of_member<I, T>> &&
                size_of_the_jump_table<T>(std::make_index_sequence<I + 1>{}) ==
                    size_of_the_jump_table<T>(std::make_index_sequence<count_of_members<T>>{});
            if constexpr (is_the_last)
                end = skip_schema<type_of_member<I, T>>(start_at(bytes_from(
                    item, argument_after_the_head_at<std::uint32_t, offset_of_the_member<T, I>()>(all))));
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (pass_the_last_dynamic_member(std::in_place_index<I>), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return end;
    } else if constexpr (container_of_elements_of_one_size<T>) {
        constexpr std::size_t size_of_the_heads = size_of_the_heads_before_the_elements<T>;
        constexpr std::size_t size_of_one = typed_vector<T> ? sizeof(std::byte) : size_of_an_element<T>();
        front_and_rest<B> heads = split_at(std::move(at), size_of_the_heads);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::uint32_t count = argument_after_the_head_at<std::uint32_t, tag_head_of<T>.size()>(
            heads.front().template first<size_of_the_heads>());
        return split_at(heads.rest(), saturating_mul(std::uint64_t{count}, std::uint64_t{size_of_one}))
            .rest();
    } else {
        const std::span<const B> item = at.remaining_bytes();
        front_and_rest<B> heads = split_at(std::move(at), size_before_the_jump_table);
        if (!heads.rest()) [[unlikely]]
            return {};
        const std::uint32_t count = argument_after_the_head_at<std::uint32_t, head_of_an_array_of_two.size()>(
            heads.front().template first<size_before_the_jump_table>());
        if (count == 0)
            return split_at(heads.rest(), size_of_the_heads_before_the_elements<T>).rest();
        front_and_rest<B> last_entry = split_at(
            start_at(bytes_from(
                item, place_of_the_element<size_before_the_jump_table, size_of_an_offset>(count - 1))),
            size_of_an_offset);
        if (!last_entry.rest()) [[unlikely]]
            return {};
        cursor<B> at_the_last =
            start_at(bytes_from(item, argument_after_the_head_at<std::uint32_t, 0>(
                                          last_entry.front().template first<size_of_an_offset>())));
        if constexpr (map<T>)
            return skip_schema<typename T::mapped_type>(
                skip_schema<typename T::key_type>(std::move(at_the_last)));
        else
            return skip_schema<std::ranges::range_value_t<T>>(std::move(at_the_last));
    }
}

template <class Container, byte B, class Report>
constexpr bool each_element_has_the_layout_or_report(std::span<const B> elements, std::span<const B> encoded,
                                                     Report &report) noexcept
{
    constexpr std::size_t size = size_of_an_element<Container>();
    return std::ranges::all_of(chunk<size>(elements), [&](const auto &bytes) {
        const auto element = std::span<const B>{bytes}.template first<size>();
        if constexpr (map<Container>) {
            using key_type = typename Container::key_type;
            using mapped_type = typename Container::mapped_type;
            return the_fixed_part_has_the_layout_or_report<true, key_type>(
                       element.template first<encoded_size_of<key_type>()>(), encoded, report) &&
                   the_fixed_part_has_the_layout_or_report<true, mapped_type>(
                       element.template last<encoded_size_of<mapped_type>()>(), encoded, report);
        } else {
            return the_fixed_part_has_the_layout_or_report<true, std::ranges::range_value_t<Container>>(
                element, encoded, report);
        }
    });
}

template <class T, byte B, class Report>
constexpr cursor<B> check_schema(cursor<B> at, std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t remaining_at_the_start = at.remaining();
    const std::size_t place = place_in(encoded, at);
    std::uint32_t count = 0;
    if constexpr (has_a_fixed_size<T>) {
        constexpr std::size_t size = encoded_size_of<T>();
        front_and_rest<B> item = split_at_or_report_the_end(std::move(at), size, encoded, report);
        if (!item.rest() || !the_fixed_part_has_the_layout_or_report<true, T>(
                                item.front().template first<size>(), encoded, report)) [[unlikely]]
            return {};
        return item.rest();
    } else if constexpr (string<T>) {
        front_and_rest<B> content =
            split_at_the_counted_items_or_report<true, major_type_of<T>, size_of_an_element<T>()>(
                std::move(at), count, encoded, report);
#if defined(WITH_UTF8CHECKS)
        if constexpr (is_a_checked_text_string<T>) {
            if (content.rest() && !is_valid_utf8(content.front())) [[unlikely]] {
                report(errc::invalid_utf8, place);
                return {};
            }
        }
#endif
        return content.rest();
    } else if constexpr (is_a_tagged_item<T>) {
        cursor<B> content = pass_the_heads_or_report<true, tag_head_of<T>>(std::move(at), encoded, report);
        return content ? check_schema<content_of_t<T>>(std::move(content), encoded, report) : cursor<B>{};
    } else if constexpr (is_an_optional<T>) {
        if (at.starts_with(initial_byte_of_null))
            return split_at(std::move(at), rfc8949::size_of_initial_byte).rest();
        return check_schema<typename T::value_type>(std::move(at), encoded, report);
    } else if constexpr (is_a_variant<T>) {
        return read_the_selected_alternative<true>(
            std::type_identity<T>{}, std::move(at), encoded, report,
            [&]<std::size_t I>(std::in_place_index_t<I>, cursor<B> item) {
                return check_schema<std::variant_alternative_t<I, T>>(std::move(item), encoded, report);
            });
    } else if constexpr (tuple_in_order<T>) {
        cursor<B> next = pass_the_heads_or_report<true, heads_of<T>>(std::move(at), encoded, report);
        const auto the_element_is_right = [&]<std::size_t I>(std::in_place_index_t<I>) {
            next = check_schema<type_of_member<I, T>>(std::move(next), encoded, report);
            return bool{next};
        };
        const bool every_element_is_right = next && [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (the_element_is_right(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return every_element_is_right ? next : cursor<B>{};
    } else if constexpr (structure<T>) {
        constexpr std::size_t size = size_of_the_fixed_part<T>();
        front_and_rest<B> fixed = split_at_or_report_the_end(std::move(at), size, encoded, report);
        if (!fixed.rest()) [[unlikely]]
            return {};
        const std::span<const B, size> all = fixed.front().template first<size>();
        if (!the_fixed_part_has_the_layout_or_report<true, T>(all, encoded, report)) [[unlikely]]
            return {};
        cursor<B> next = fixed.rest();
        const auto the_member_is_right = [&]<std::size_t I>(std::in_place_index_t<I>) {
            if constexpr (has_a_fixed_size<type_of_member<I, T>>) {
                return true;
            } else {
                if (!the_entry_names_the_start_or_report<false>(
                        part<offset_of_the_member<T, I>(), size_of_an_offset>(all),
                        remaining_at_the_start - next.remaining(), encoded, report)) [[unlikely]]
                    return false;
                next = check_schema<type_of_member<I, T>>(std::move(next), encoded, report);
                return bool{next};
            }
        };
        const bool every_member_is_right = [&]<std::size_t... I>(std::index_sequence<I...>) {
            return (the_member_is_right(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<count_of_members<T>>{});
        return every_member_is_right ? next : cursor<B>{};
    } else if constexpr (container_of_elements_of_one_size<T>) {
        constexpr std::size_t size_of_one = typed_vector<T> ? sizeof(std::byte) : size_of_an_element<T>();
        cursor<B> after_the_tag =
            pass_the_heads_or_report<true, tag_head_of<T>>(std::move(at), encoded, report);
        if (!after_the_tag) [[unlikely]]
            return {};
        const front_and_rest<B> content =
            split_at_the_counted_items_or_report<true, major_type_of_the_container<T>, size_of_one>(
                std::move(after_the_tag), count, encoded, report);
        if (!content.rest()) [[unlikely]]
            return {};
        if constexpr (typed_vector<T>) {
            if (!the_bytes_hold_whole_elements<std::ranges::range_value_t<T>>(count)) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        } else {
            if (!each_element_has_the_layout_or_report<T>(content.front(), encoded, report)) [[unlikely]]
                return {};
        }
        return content.rest();
    } else {
        const front_and_rest<B> table =
            read_the_jump_table_of<true, T>(std::move(at), count, encoded, report);
        if (!table.rest()) [[unlikely]]
            return {};
        if constexpr (is_a_std_array<T>) {
            if (count != std::tuple_size_v<T>) [[unlikely]] {
                report(errc::incorrect_type, place);
                return {};
            }
        }
        return read_each_item_of_the_jump_table<true>(
            table.front(), table.rest(), remaining_at_the_start, encoded, report, [&](cursor<B> next) {
                if constexpr (map<T>) {
                    cursor<B> value = check_schema<typename T::key_type>(std::move(next), encoded, report);
                    return value ? check_schema<typename T::mapped_type>(std::move(value), encoded, report)
                                 : cursor<B>{};
                } else {
                    return check_schema<std::ranges::range_value_t<T>>(std::move(next), encoded, report);
                }
            });
    }
}

struct viewed_message {
    std::span<const std::byte> bytes{};
    decode_result first_error{0, errc::unexpected_end};

    constexpr bool has_an_error() const noexcept { return first_error.ec != errc{}; }
    CBOR_COLD CBOR_NOINLINE constexpr void
    note_an_error_at_the_entry(errc ec, std::span<const std::byte> entry) noexcept
    {
        if (!has_an_error())
            first_error = {place_in(bytes, entry), ec};
    }
};

struct report_at_the_entry {
    static constexpr bool is_wanted = false;
    std::span<const std::byte> entry;
    viewed_message *message;
    constexpr void operator()(errc ec, std::size_t) const noexcept
    {
        message->note_an_error_at_the_entry(ec, entry);
    }
};

template <std::size_t Size> inline constexpr std::array<std::byte, Size> bytes_of_zero{};

template <class T, auto Member> consteval std::size_t index_of_the_member()
{
    std::size_t found = count_of_members<T>;
    std::allocator<T> storage;
    T *const place = storage.allocate(1);
    const auto compare_the_place = [&]<std::size_t I>(std::in_place_index_t<I>) {
        if constexpr (std::same_as<decltype(Member), type_of_member<I, T> T::*>)
            if (std::addressof(place->*Member) == std::addressof(member<I>(*place)))
                found = I;
    };
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (compare_the_place(std::in_place_index<I>), ...);
    }(std::make_index_sequence<count_of_members<T>>{});
    storage.deallocate(place, 1);
    return found;
}

template <class T, auto Member>
concept member_on_the_wire = std::is_member_object_pointer_v<decltype(Member)> &&
                             index_of_the_member<T, Member>() < count_of_members<T>;

template <class M> constexpr auto read_in_place(std::span<const std::byte> item, report_at_the_entry report);

template <std::size_t Least>
    requires(Least > 0)
constexpr std::span<const std::byte> bytes_that_hold(std::span<const std::byte> item,
                                                     std::uint32_t offset) noexcept
{
    if (std::uint64_t{offset} + Least > item.size()) [[unlikely]]
        return {};
    return item.subspan(offset);
}

template <string M>
constexpr auto read_the_string_in_place_at(std::span<const std::byte> item, std::uint32_t offset,
                                           report_at_the_entry report) noexcept
{
    std::span<const std::byte> content{};
    const std::uint64_t place = std::uint64_t{offset} + size_of_an_offset;
    if (place > item.size()) [[unlikely]] {
        report(errc::unexpected_end, 0);
    } else {
        const std::uint64_t size = std::uint64_t{argument_after_the_head_at<std::uint32_t, 0>(
                                       item.subspan(offset).template first<size_of_an_offset>())} *
                                   size_of_an_element<M>();
        if (place + size > item.size()) [[unlikely]]
            report(errc::unexpected_end, 0);
        else
            content = item.subspan(static_cast<std::size_t>(place), static_cast<std::size_t>(size));
    }
    if constexpr (text_string<M>)
        return std::string_view{view_as<char>(content)};
    else
        return view_as<std::ranges::range_value_t<M>>(content);
}

template <class T> class CBOR_VIEW struct_in_place
{
    static constexpr std::size_t size = size_of_the_fixed_part<T>();
    std::span<const std::byte> item;
    viewed_message *message;

    constexpr struct_in_place(std::span<const std::byte> that_holds_the_fixed_part,
                              viewed_message *viewed) noexcept
        : item{that_holds_the_fixed_part}, message{viewed}
    {
    }
    template <class Container> friend class elements_in_place;

  public:
    constexpr struct_in_place(std::span<const std::byte> from, report_at_the_entry report) noexcept
        : item{from}, message{report.message}
    {
        if (from.size() < size) [[unlikely]] {
            report(errc::unexpected_end, 0);
            item = bytes_of_zero<size>;
        }
    }
    /// Gives the member that `Member` names, as `cbor::schema::view::get` does.
    template <auto Member>
        requires member_on_the_wire<T, Member>
    CBOR_FLATTEN constexpr auto get() const
    {
        constexpr std::size_t index = index_of_the_member<T, Member>();
        constexpr std::size_t offset = offset_of_the_member<T, index>();
        using type = type_of_member<index, T>;
        const std::span<const std::byte, size> all = item.first<size>();
        if constexpr (has_a_fixed_size<type>) {
            type value{};
            load<type, offset>(all, value);
            return value;
        } else if constexpr (string<type>) {
            return read_the_string_in_place_at<type>(
                item, argument_after_the_head_at<std::uint32_t, offset>(all),
                report_at_the_entry{part<offset, size_of_an_offset>(all), message});
        } else {
            return read_in_place<type>(
                bytes_from(item, argument_after_the_head_at<std::uint32_t, offset>(all)),
                report_at_the_entry{part<offset, size_of_an_offset>(all), message});
        }
    }
};

template <class Container> constexpr std::size_t size_of_an_entry_of() noexcept
{
    if constexpr (container_of_elements_of_one_size<Container>)
        return size_of_an_element<Container>();
    else
        return size_of_an_offset;
}

template <class Container>
constexpr auto read_the_element_in_place(std::span<const std::byte, size_of_an_entry_of<Container>()> entry,
                                         std::span<const std::byte> item, viewed_message *message)
{
    const report_at_the_entry report{entry, message};
    if constexpr (typed_vector<Container>) {
        return from_little_endian<std::ranges::range_value_t<Container>>(entry);
    } else if constexpr (map<Container>) {
        using key_type = typename Container::key_type;
        using mapped_type = typename Container::mapped_type;
        if constexpr (map_of_fixed_pairs<Container>)
            return std::pair{
                read_in_place<key_type>(entry, report),
                read_in_place<mapped_type>(entry.template last<encoded_size_of<mapped_type>()>(), report)};
        else
            return std::pair{
                read_in_place<key_type>(item, report),
                read_in_place<mapped_type>(skip_schema<key_type>(start_at(item)).remaining_bytes(), report)};
    } else if constexpr (container_of_elements_of_one_size<Container>) {
        return read_in_place<std::ranges::range_value_t<Container>>(entry, report);
    } else {
        return read_in_place<std::ranges::range_value_t<Container>>(item, report);
    }
}

template <class Container> consteval std::size_t least_size_of_an_element_in_place() noexcept
{
    if constexpr (map<Container>)
        return least_size_of_a_dynamic_element<typename Container::key_type>();
    else
        return least_size_of_a_dynamic_element<std::ranges::range_value_t<Container>>();
}

template <class Container> class CBOR_VIEW elements_in_place : public std::ranges::view_base
{
    static constexpr bool elements_have_one_size = container_of_elements_of_one_size<Container>;
    static constexpr std::size_t size_of_an_entry = size_of_an_entry_of<Container>();
    std::span<const std::byte> item;
    std::span<const std::byte> entries{};
    viewed_message *message;

    static constexpr std::span<const std::byte> find_the_entries(std::span<const std::byte> item,
                                                                 report_at_the_entry report) noexcept
    {
        std::uint32_t count = 0;
        if constexpr (elements_have_one_size) {
            constexpr std::size_t size_of_one =
                typed_vector<Container> ? sizeof(std::byte) : size_of_an_entry;
            const std::span<const std::byte> found =
                split_at_the_counted_items_or_report<false, major_type_of_the_container<Container>,
                                                     size_of_one>(
                    split_at(start_at(item), tag_head_of<Container>.size()).rest(), count, item, report)
                    .front();
            if constexpr (typed_vector<Container>)
                return found.first(found.size() - found.size() % size_of_an_entry);
            else
                return found;
        } else {
            return split_at_the_counted_items_or_report<false, major_type::array, size_of_an_entry>(
                       split_at(start_at(item), head_of_an_array_of_two.size()).rest(), count, item, report)
                .front();
        }
    }

  public:
    constexpr elements_in_place(std::span<const std::byte> from, report_at_the_entry report) noexcept
        : item{from}, entries{find_the_entries(from, report)}, message{report.message}
    {
    }

    class CBOR_VIEW iterator
    {
        std::span<const std::byte> item;
        std::span<const std::byte> entries;
        viewed_message *message;
        std::span<const std::byte> element{};
        bool stands_on_an_element = false;

        constexpr void find_the_element() noexcept
        {
            if constexpr (!elements_have_one_size) {
                stands_on_an_element = false;
                if (entries.empty() || message->has_an_error())
                    return;
                const auto entry = entries.template first<size_of_an_entry>();
                element = bytes_that_hold<least_size_of_an_element_in_place<Container>()>(
                    item, argument_after_the_head_at<std::uint32_t, 0>(entry));
                if (element.empty()) [[unlikely]] {
                    message->note_an_error_at_the_entry(errc::unexpected_end, entry);
                    return;
                }
                stands_on_an_element = true;
            }
        }

      public:
        using iterator_concept = std::input_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = decltype(read_the_element_in_place<Container>(
            std::declval<std::span<const std::byte, size_of_an_entry>>(), {}, nullptr));

        constexpr iterator(std::span<const std::byte> list, std::span<const std::byte> all_entries,
                           viewed_message *viewed) noexcept
            : item{list}, entries{all_entries}, message{viewed}
        {
            find_the_element();
        }
        constexpr value_type operator*() const
        {
            if (*this == std::default_sentinel) [[unlikely]]
                throw_invalid_argument(view_has_no_such_element);
            if constexpr (!elements_have_one_size && !map<Container> &&
                          structure<std::ranges::range_value_t<Container>>)
                return value_type{element, message};
            else
                return read_the_element_in_place<Container>(entries.template first<size_of_an_entry>(),
                                                            element, message);
        }
        constexpr iterator &operator++() noexcept
        {
            entries = entries.subspan(size_of_an_entry);
            find_the_element();
            return *this;
        }
        constexpr void operator++(int) noexcept { ++*this; }
        constexpr bool operator==(std::default_sentinel_t) const noexcept
        {
            if constexpr (elements_have_one_size)
                return entries.empty();
            else
                return !stands_on_an_element;
        }
    };

    constexpr iterator begin() const noexcept { return {item, entries, message}; }
    constexpr std::default_sentinel_t end() const noexcept { return {}; }
    /// The count of elements that the message names. A loop ends earlier where an element does not lie inside
    /// the message.
    constexpr std::size_t size() const noexcept { return entries.size() / size_of_an_entry; }
    constexpr bool empty() const noexcept { return entries.empty(); }
    /// Gives the element at `index`. An `index` that is not below `size()` is a wrong use and throws
    /// `std::invalid_argument`.
    constexpr typename iterator::value_type operator[](std::size_t index) const
    {
        if (index >= size()) [[unlikely]]
            throw_invalid_argument(view_has_no_such_element);
        const auto entry = entries.subspan(index * size_of_an_entry).template first<size_of_an_entry>();
        if constexpr (elements_have_one_size)
            return read_the_element_in_place<Container>(entry, {}, message);
        else
            return read_the_element_in_place<Container>(
                entry, bytes_from(item, argument_after_the_head_at<std::uint32_t, 0>(entry)), message);
    }
};

template <class M> constexpr auto read_in_place(std::span<const std::byte> item, report_at_the_entry report)
{
    if constexpr (has_a_fixed_size<M>) {
        constexpr std::size_t size = encoded_size_of<M>();
        M value{};
        if (item.size() < size) [[unlikely]]
            report(errc::unexpected_end, 0);
        else
            load<M, 0>(item.first<size>(), value);
        return value;
    } else if constexpr (string<M>) {
        return read_the_string_in_place_at<M>(item, 0, report);
    } else if constexpr (is_a_tagged_item<M>) {
        return read_in_place<content_of_t<M>>(
            split_at(start_at(item), tag_head_of<M>.size()).rest().remaining_bytes(), report);
    } else if constexpr (is_an_optional<M>) {
        using content = decltype(read_in_place<typename M::value_type>(item, report));
        if (item.empty()) [[unlikely]] {
            report(errc::unexpected_end, 0);
            return std::optional<content>{};
        }
        if (start_at(item).starts_with(initial_byte_of_null))
            return std::optional<content>{};
        return std::optional<content>{read_in_place<typename M::value_type>(item, report)};
    } else if constexpr (is_a_variant<M>) {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            using alternatives =
                std::variant<decltype(read_in_place<std::variant_alternative_t<I, M>>(item, report))...>;
            std::optional<alternatives> value;
            std::ignore = read_the_selected_alternative<false>(
                std::type_identity<M>{}, start_at(item), item, report,
                [&]<std::size_t Selected>(std::in_place_index_t<Selected>, cursor<std::byte> at) {
                    value.emplace(
                        std::in_place_index<Selected>,
                        read_in_place<std::variant_alternative_t<Selected, M>>(at.remaining_bytes(), report));
                    return at;
                });
            if (!value) [[unlikely]]
                value.emplace(std::in_place_index<0>,
                              read_in_place<std::variant_alternative_t<0, M>>({}, report));
            return *std::move(value);
        }(std::make_index_sequence<std::variant_size_v<M>>{});
    } else if constexpr (tuple_in_order<M>) {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            cursor<std::byte> next = split_at(start_at(item), heads_of<M>.size()).rest();
            const auto read_the_next = [&]<std::size_t At>(std::in_place_index_t<At>) {
                const std::span<const std::byte> from = next.remaining_bytes();
                next = skip_schema<type_of_member<At, M>>(std::move(next));
                return read_in_place<type_of_member<At, M>>(from, report);
            };
            return std::tuple<decltype(read_the_next(std::in_place_index<I>))...>{
                read_the_next(std::in_place_index<I>)...};
        }(std::make_index_sequence<count_of_members<M>>{});
    } else if constexpr (structure<M>) {
        return struct_in_place<M>{item, report};
    } else {
        return elements_in_place<M>{item, report};
    }
}

struct reader_of_a_view {
    template <bool types_are_checked, class T, byte B>
    static constexpr decode_result read(std::span<const B> encoded, viewed_message &message)
    {
        const decode_result r = find_the_end<types_are_checked, T>(encoded);
        message = r ? viewed_message{view_as<std::byte>(encoded.first(r.offset)), r} : viewed_message{{}, r};
        return r;
    }

  private:
    template <bool types_are_checked, class T, byte B>
    static constexpr decode_result find_the_end(std::span<const B> encoded)
    {
        if constexpr (types_are_checked) {
            no_report quiet;
            const cursor<B> end = check_schema<T>(start_at(encoded), encoded, quiet);
            if (end) [[likely]]
                return {place_in(encoded, end), errc{}};
            report_of_the_error report;
            std::ignore = check_schema<T>(start_at(encoded), encoded, report);
            return report.found;
        } else {
            const cursor<B> end = skip_schema<T>(start_at(encoded));
            if (!end) [[unlikely]]
                return {encoded.size(), errc::unexpected_end};
            if (place_in(encoded, end) < size_of_the_fixed_part<T>()) [[unlikely]]
                return {0, errc::incorrect_type};
            return {place_in(encoded, end), errc{}};
        }
    }
};

template <class T, path_expression Path, std::size_t K>
inline constexpr std::size_t index_of_the_member_at_the_segment = [] {
    const std::array<std::string_view, count_of_members<T>> names = names_of_members<T>();
    const segment &step = std::get<K>(Path.segments);
    const std::string_view name{
        std::span<const char>{Path.view()}.subspan(step.start_of_the_name, step.size_of_the_name)};
    return static_cast<std::size_t>(std::ranges::distance(names.begin(), std::ranges::find(names, name)));
}();

template <class Named, class V>
concept is_read_as = std::same_as<Named, V> ||
#if defined(CBOR_HAS_REFLECTION_AND_SIMD)
                     std::same_as<filled_in_one_piece<Named>, V> ||
#endif
                     (text_string<Named> && text_string<V> && !is_a_checked_text_string<Named> &&
                      !is_a_checked_text_string<V>) ||
                     (byte_string<Named> && byte_string<V>);

template <class Current, path_expression Path, std::size_t K> struct type_at_the_schema_path {};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && !is_an_optional<Current>)
struct type_at_the_schema_path<Current, Path, K> : std::type_identity<Current> {};
template <class Current, path_expression Path, std::size_t K>
    requires is_an_optional<Current>
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<typename Current::value_type, Path, K> {};
template <structure Current, path_expression Path, std::size_t K>
    requires(K < Path.count && std::get<K>(Path.segments).is_a_name &&
             index_of_the_member_at_the_segment<Current, Path, K> < count_of_members<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>,
                              Path, K + 1> {};
template <class Current, path_expression Path, std::size_t K>
    requires(K < Path.count && !std::get<K>(Path.segments).is_a_name &&
             (is_a_sequence_of_any_count<Current> || is_a_std_array<Current>) && !byte_string<Current> &&
             !byte_string_of_fixed_size<Current>)
struct type_at_the_schema_path<Current, Path, K>
    : type_at_the_schema_path<std::ranges::range_value_t<Current>, Path, K + 1> {};

template <class L> struct given_by_a_walk : std::type_identity<L> {};
template <text_string L>
    requires(!is_a_checked_text_string<L>)
struct given_by_a_walk<L> : std::type_identity<std::string_view> {};
template <byte_string L> struct given_by_a_walk<L> : std::type_identity<std::span<const std::byte>> {};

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

template <class V> constexpr decode_result reset_and_give(V &value, decode_result error)
{
    if constexpr (!is_a_walk_of_a_schema<V>)
        empty_and_keep_the_allocator(value);
    return error;
}

template <bool types_are_checked, bool goes_forward_only, byte B>
constexpr bool the_entry_names_the_start(std::span<const B, size_of_an_offset> entry, std::uint64_t start,
                                         std::size_t least_start) noexcept
{
    return (!types_are_checked || byte_at<0>(entry) == head_of<std::uint32_t>()) &&
           (!goes_forward_only || start >= least_start);
}

template <bool types_are_checked, bool goes_forward_only, path_expression Path, std::size_t K, class Current,
          byte B, class V, class Arguments>
CBOR_FLATTEN constexpr decode_result read_at_the_schema_path(std::span<const B> item,
                                                             std::span<const B> encoded,
                                                             const Arguments &arguments, V &value)
{
    static_assert(goes_forward_only == Path.selects_several_items());
    const std::size_t place = encoded.size() - item.size();
    report_of_the_error report;
    if constexpr (K == Path.count && !(is_an_optional<Current> && !is_an_optional<V>)) {
        static_assert(is_read_as<Current, V>,
                      "cbor: the value has the type of the member that the path names");
        const cursor<B> end = read_schema<types_are_checked>(start_at(item), value, encoded, report);
        if (!end) [[unlikely]]
            return reset_and_give(value, report.found);
        return {goes_forward_only ? place_in(encoded, end) : place, errc{}};
    } else if constexpr (is_an_optional<Current>) {
        if (start_at(item).starts_with(initial_byte_of_null)) [[unlikely]]
            return reset_and_give(value, {place, errc::path_not_found});
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K,
                                       typename Current::value_type>(item, encoded, arguments, value);
    } else if constexpr (is_a_pair_or_a_tuple<Current>) {
        static_assert(!std::get<K>(Path.segments).is_a_name,
                      "cbor: an index of the path selects an element of a std::pair or of a std::tuple");
        static_assert(
            !std::get<K>(Path.segments).takes_an_argument && !std::get<K>(Path.segments).is_a_slice,
            "cbor: the index of an element of a std::pair or of a std::tuple is written in the path, "
            "because the type of the element follows from it");
        constexpr std::size_t count_of_the_elements = count_of_members<Current>;
        constexpr std::size_t I =
            std::size_t{count_of_elements_before(std::get<K>(Path.segments).index, count_of_the_elements)};
        static_assert(I < count_of_the_elements,
                      "cbor: the std::pair or the std::tuple has no element at the index of the path");
        cursor<B> next =
            pass_the_heads_or_report<types_are_checked, heads_of<Current>>(start_at(item), encoded, report);
        if (!next) [[unlikely]]
            return reset_and_give(value, report.found);
        [&]<std::size_t... J>(std::index_sequence<J...>) {
            ((next = skip_schema<type_of_member<J, Current>>(std::move(next))), ...);
        }(std::make_index_sequence<I>{});
        if (!next) [[unlikely]]
            return reset_and_give(value, {encoded.size(), errc::unexpected_end});
        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1,
                                       type_of_member<I, Current>>(next.remaining_bytes(), encoded, arguments,
                                                                   value);
    } else if constexpr (std::get<K>(Path.segments).is_a_name) {
        static_assert(structure<Current>, "cbor: a name of the path selects a member of a struct");
        constexpr std::size_t I = index_of_the_member_at_the_segment<Current, Path, K>;
        static_assert(I < count_of_members<Current>,
                      "cbor: the struct has no member with the name of the path");
        using M = type_of_member<I, Current>;
        constexpr std::size_t size = size_of_the_fixed_part<Current>();
        constexpr std::size_t offset = offset_of_the_member<Current, I>();
        if (item.size() < size) [[unlikely]]
            return reset_and_give(value, {encoded.size(), errc::unexpected_end});
        if (!starts_with_the_heads<types_are_checked, heads_of<Current>, size>(item)) [[unlikely]]
            return reset_and_give(value, {place, errc::incorrect_type});
        if constexpr (has_a_fixed_size<M>) {
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(
                bytes_from(item, offset), encoded, arguments, value);
        } else {
            const auto entry = part<offset, size_of_an_offset>(item.template first<size>());
            const std::uint64_t start = argument_after_the_head_at<std::uint32_t, 0>(entry);
            if (!the_entry_names_the_start<types_are_checked, goes_forward_only>(entry, start, size))
                [[unlikely]]
                return reset_and_give(value, {place + offset, errc::incorrect_type});
            return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, M>(
                bytes_from(item, start), encoded, arguments, value);
        }
    } else {
        static_assert(
            (is_a_sequence_of_any_count<Current> || is_a_std_array<Current>) && !byte_string<Current> &&
                !byte_string_of_fixed_size<Current>,
            "cbor: an index or a selector of the path selects from a std::vector, a std::deque, a std::list, "
            "a std::span or a std::array; a byte string has no elements");
        using E = std::ranges::range_value_t<Current>;
        constexpr bool takes_an_argument = std::get<K>(Path.segments).takes_an_argument;
        constexpr bool is_a_slice = std::get<K>(Path.segments).is_a_slice;
        const auto count_before_the_index = [&](std::uint64_t count) -> std::uint64_t {
            if constexpr (takes_an_argument)
                return count_of_elements_before_an_argument(
                    std::get<Path.count_of_arguments_before(K)>(arguments), count);
            else
                return count_of_elements_before(std::get<K>(Path.segments).index, count);
        };
        const auto read_what_the_segment_selects = [&](std::uint64_t count, std::size_t &end_of_the_reads,
                                                       const auto &read_the_element) -> decode_result {
            if constexpr (!is_a_slice) {
                const std::uint64_t before = count_before_the_index(count);
                if (before == count) [[unlikely]]
                    return reset_and_give(value, {place, errc::path_not_found});
                return read_the_element(before, value);
            } else {
                static_assert(is_a_walk_of_a_schema<V>,
                              "cbor: the value of a path with a selector is a function");
                if (!value.an_array_was_entered) {
                    value.an_array_was_entered = true;
                    value.place_of_the_first_array = place;
                }
                const std::uint64_t lower = bound_of_a_slice(std::get<K>(Path.segments).index, count);
                const std::uint64_t upper = std::get<K>(Path.segments).has_an_end
                                                ? bound_of_a_slice(std::get<K>(Path.segments).end, count)
                                                : count;
                const std::uint64_t step = static_cast<std::uint64_t>(std::get<K>(Path.segments).step);
                if (step == 0 || lower >= upper)
                    return {end_of_the_reads, errc{}};
                for (std::uint64_t before = lower;; before += step) {
                    decode_result of_the_element{0, errc{}};
                    if constexpr (a_selector_stands_behind_segment<Path, K>()) {
                        of_the_element = read_the_element(before, value);
                    } else {
                        of_the_element = read_the_element(before, value.leaf);
                        if (of_the_element.ec == errc{}) [[likely]] {
                            if constexpr (is_filled_in_one_piece<std::remove_cvref_t<decltype(value.leaf)>>)
                                value.each(std::as_const(value.leaf.item));
                            else
                                value.each(std::as_const(value.leaf));
                        }
                    }
                    if (of_the_element.ec == errc{}) [[likely]]
                        end_of_the_reads = of_the_element.offset;
                    else if (of_the_element.ec != errc::path_not_found)
                        return of_the_element;
                    if (upper - before <= step)
                        return {end_of_the_reads, errc{}};
                }
            }
        };
        constexpr bool elements_have_one_size = has_a_fixed_size<E>;
        constexpr std::size_t size_of_the_heads = [] {
            if constexpr (has_a_fixed_size<Current>)
                return heads_of<Current>.size();
            else
                return heads_up_to_the_count_of<Current>.size() + sizeof(std::uint32_t);
        }();
        constexpr std::size_t size_of_one = [] {
            if constexpr (elements_have_one_size)
                return size_of_an_element<Current>();
            else
                return size_of_an_offset;
        }();
        std::uint64_t count = 0;
        if constexpr (has_a_fixed_size<Current>) {
            count = std::tuple_size_v<Current>;
            static_assert(std::in_range<std::uint32_t>(std::tuple_size_v<Current>));
            static_assert(
                takes_an_argument || is_a_slice ||
                    count_of_elements_before(std::get<K>(Path.segments).index, std::tuple_size_v<Current>) <
                        std::tuple_size_v<Current>,
                "cbor: the std::array has no element at the index of the path");
            constexpr std::size_t size = encoded_size_of<Current>();
            if (item.size() < size) [[unlikely]]
                return reset_and_give(value, {encoded.size(), errc::unexpected_end});
            if (!starts_with_the_heads<types_are_checked, heads_of<Current>, size>(item)) [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
        } else {
            constexpr auto heads_up_to_the_count = heads_up_to_the_count_of<Current>;
            if (item.size() < size_of_the_heads) [[unlikely]]
                return reset_and_give(value, {encoded.size(), errc::unexpected_end});
            if (!starts_with_the_heads<types_are_checked, heads_up_to_the_count, size_of_the_heads>(item))
                [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
            count = argument_after_the_head_at<std::uint32_t, size_of_the_heads - size_of_an_offset>(
                item.template first<size_of_the_heads>());
        }
        if constexpr (typed_vector<Current>) {
            if (types_are_checked && !the_bytes_hold_whole_elements<E>(count)) [[unlikely]]
                return reset_and_give(value, {place, errc::incorrect_type});
            count >>= shift_of_a_typed_array<E>;
        }
        if constexpr (element_of_a_typed_array<E>) {
            static_assert(K + 1 == Path.count,
                          "cbor: an element of a container of numbers is the end of a path");
            static_assert(is_a_slice || std::same_as<E, V>,
                          "cbor: the value has the type of the element that the path names");
        }
        std::size_t end_of_the_reads = place + size_of_the_heads;
        if constexpr (!elements_have_one_size)
            end_of_the_reads = saturating_add(
                place, saturating_cast<std::size_t>(
                           place_of_the_element<size_of_the_heads + size_of_an_offset, size_of_one>(count)));
        return read_what_the_segment_selects(
            count, end_of_the_reads, [&](std::uint64_t before, auto &into) -> decode_result {
                const std::span<const B> at_the_index =
                    bytes_from(item, place_of_the_element<size_of_the_heads, size_of_one>(before));
                if constexpr (elements_have_one_size && !element_of_a_typed_array<E>) {
                    return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                        at_the_index, encoded, arguments, into);
                } else {
                    if (at_the_index.size() < size_of_one) [[unlikely]]
                        return reset_and_give(into, {encoded.size(), errc::unexpected_end});
                    if constexpr (elements_have_one_size) {
                        into = from_little_endian<E>(at_the_index.template first<size_of_one>());
                        return {encoded.size() - at_the_index.size() + (goes_forward_only ? size_of_one : 0),
                                errc{}};
                    } else {
                        const auto entry = at_the_index.template first<size_of_an_offset>();
                        const std::uint64_t start = argument_after_the_head_at<std::uint32_t, 0>(entry);
                        if (!the_entry_names_the_start<types_are_checked, goes_forward_only>(
                                entry, start, end_of_the_reads - place)) [[unlikely]]
                            return reset_and_give(
                                into, {encoded.size() - at_the_index.size(), errc::incorrect_type});
                        return read_at_the_schema_path<types_are_checked, goes_forward_only, Path, K + 1, E>(
                            bytes_from(item, start), encoded, arguments, into);
                    }
                }
            });
    }
}

template <class T, path_expression Path>
using leaf_of_the_walk = typename given_by_a_walk<typename type_at_the_schema_path<T, Path, 0>::type>::type;

template <class T, auto Path, class F>
concept takes_each_item_of_the_walk = Path.selects_several_items() && requires {
    typename leaf_of_the_walk<T, Path>;
} && std::invocable<F &, const leaf_of_the_walk<T, Path> &>;

template <bool types_are_checked, class T, path_expression Path, byte B, class F, class Arguments>
constexpr decode_result call_for_each_item_at_the_schema_path(std::span<const B> bytes, F &each,
                                                              const Arguments &arguments)
{
    walk_of_a_schema<F, leaf_that_the_walk_fills<F, leaf_of_the_walk<T, Path>>> walk{each};
    const decode_result of_the_walk =
        read_at_the_schema_path<types_are_checked, true, Path, 0, T>(bytes, bytes, arguments, walk);
    if (of_the_walk.ec != errc{}) [[unlikely]]
        return of_the_walk;
    return {walk.place_of_the_first_array, errc{}};
}

template <class Current, path_expression Path, std::size_t K> struct item_at_the_path {};
template <class Current, path_expression Path, std::size_t K>
    requires(K == Path.count && has_a_fixed_size<Current>)
struct item_at_the_path<Current, Path, K> : std::type_identity<Current> {
    static constexpr std::size_t place = 0;
};
template <structure Current, path_expression Path, std::size_t K>
    requires(
        K < Path.count && std::get<K>(Path.segments).is_a_name &&
        index_of_the_member_at_the_segment<Current, Path, K> < count_of_members<Current> &&
        has_a_fixed_size<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>> &&
        requires {
            typename item_at_the_path<
                type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                K + 1>::type;
        })
struct item_at_the_path<Current, Path, K>
    : item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                       K + 1> {
    static constexpr std::size_t place =
        offset_of_the_member<Current, index_of_the_member_at_the_segment<Current, Path, K>>() +
        item_at_the_path<type_of_member<index_of_the_member_at_the_segment<Current, Path, K>, Current>, Path,
                         K + 1>::place;
};
template <class E, std::size_t N, path_expression Path, std::size_t K>
    requires(K < Path.count && !std::get<K>(Path.segments).is_a_name &&
             !std::get<K>(Path.segments).takes_an_argument && !std::get<K>(Path.segments).is_a_slice &&
             !typed_std_array<std::array<E, N>> && !byte_string_of_fixed_size<std::array<E, N>> &&
             count_of_elements_before(std::get<K>(Path.segments).index, N) < N &&
             requires { typename item_at_the_path<E, Path, K + 1>::type; })
struct item_at_the_path<std::array<E, N>, Path, K> : item_at_the_path<E, Path, K + 1> {
    static constexpr std::size_t place =
        offset_of_the_element<std::array<E, N>,
                              std::size_t{count_of_elements_before(std::get<K>(Path.segments).index, N)}>() +
        item_at_the_path<E, Path, K + 1>::place;
};

template <class T, auto Path>
concept names_an_item_of_fixed_place = requires { typename item_at_the_path<T, Path, 0>::type; };

template <class Current, path_expression Path, std::size_t K, std::size_t At, class Give>
constexpr bool visit_the_heads_on_the_way(Give &give) noexcept
{
    if constexpr (K == Path.count) {
        return visit_the_layout<Current, At>(give);
    } else if constexpr (structure<Current>) {
        constexpr std::size_t I = index_of_the_member_at_the_segment<Current, Path, K>;
        return visit_the_heads_of_the_struct<Current, At>(give) &&
               visit_the_heads_on_the_way<type_of_member<I, Current>, Path, K + 1,
                                          At + offset_of_the_member<Current, I>()>(give);
    } else {
        constexpr std::size_t I = std::size_t{
            count_of_elements_before(std::get<K>(Path.segments).index, std::tuple_size_v<Current>)};
        return give(heads_on_the_wire<heads_of<Current>>{}, place_at<At>{}) &&
               visit_the_heads_on_the_way<typename Current::value_type, Path, K + 1,
                                          At + offset_of_the_element<Current, I>()>(give);
    }
}

template <class T> constexpr void throw_a_length_error_unless_a_uint32_counts_the_bytes_of(const T &value)
{
    if (!std::in_range<std::uint32_t>(size_of_the_encoding(value))) [[unlikely]]
        throw_length_error(message_is_too_large);
}

} // namespace detail

namespace schema
{

/// Reads the members of a `T` where they lie in the message, each at the moment of its use, with no copy and
/// no object of `T`. `T` is the struct that `encode` takes. `decode(encoded, view)` or
/// `unverified_decode(encoded, view)` binds it to a message.
///
///     cbor::schema::view<lot> parked;
///     auto r = cbor::schema::unverified_decode(encoded, parked);
///     if (!r)
///         return r;
///     for (auto car : parked.get<&lot::cars>())
///         sum += car.get<&car::weight>();
///     if (!parked)
///         return parked.result();
///
/// A read never leaves the message. Where an item does not lie inside the message, the view keeps the first
/// error, the read gives an empty text, an empty list or some value of the type, and each loop over elements
/// of dynamic size ends by itself. The bytes of the message live as long as the view, and the view lives as
/// long as each item that came from it. Another decode into the view ends the use of these items. One thread
/// uses a view at a time. The view is read and is not written.
template <detail::schema_struct T> class view
{
    detail::viewed_message message;

    template <range_of_bytes R, detail::schema_struct U>
        requires std::ranges::borrowed_range<R>
    friend constexpr const decode_result decode(R &&encoded, view<U> &value);
    template <range_of_bytes R, detail::schema_struct U>
        requires std::ranges::borrowed_range<R>
    friend constexpr const decode_result unverified_decode(R &&encoded, view<U> &value);

  public:
    constexpr view() noexcept = default;
    view(const view &) = delete;
    view &operator=(const view &) = delete;
    constexpr ~view() = default;

    /// Gives the member that `Member` names, as in `get<&car::weight>()`. A member of a fixed size comes as
    /// itself, a text as a `std::string_view`, a byte string as a `std::span<const std::byte>`, and a struct
    /// of dynamic size as an object with the same `get`. A container comes as a range of its elements, with
    /// `size`, `empty` and `operator[]`; an element of a map is a `std::pair` of the key and the value. A
    /// `std::optional`, a `std::variant` and a `std::tuple` come as themselves and hold what is read in
    /// place.
    template <auto Member>
        requires detail::member_on_the_wire<T, Member>
    constexpr auto get() &
    {
        return detail::struct_in_place<T>{message.bytes, detail::report_at_the_entry{message.bytes, &message}}
            .template get<Member>();
    }
    /// Does not compile: the items that come from a view end with it.
    template <auto Member> constexpr auto get() && = delete;

    /// Gives the first error of the decode and of all reads since then, or a success. The offset of an error
    /// is the place in the message that names the item outside; the offset of a success is the size of the
    /// message. A view that no decode has bound holds an error.
    constexpr const decode_result result() const noexcept { return message.first_error; }
    /// Says whether no error happened, as `result` does.
    constexpr explicit operator bool() const noexcept { return !message.has_an_error(); }
};

/// Writes `value` to the start of `destination` as one data item of a fixed size. It throws
/// `std::invalid_argument` for a `std::chrono::year_month_day` that is no date of the calendar. `destination`
/// is a contiguous range of bytes of a fixed size that outlives the call, such as a `std::array`, a C array
/// or a `std::span`.
template <detail::output_range_of_bytes R, detail::schema_struct_of_fixed_size T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    sink.put(detail::encoded(value));
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item of a fixed size. It throws `std::invalid_argument` for a
/// `std::chrono::year_month_day` that is no date of the calendar; `destination` then holds what it held
/// before. It returns the size of `destination` after the item.
template <byte B, class A, detail::schema_struct_of_fixed_size T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    if constexpr (std::same_as<B, std::byte>) {
        constexpr std::size_t size = detail::encoded_size_of<T>();
        detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
        detail::growing_sink<B, A> sink{destination};
        detail::store<T, 0>(sink.room_for(size).template first<size>(), value);
        guard.is_kept = true;
    } else {
        detail::growing_sink<B, A> sink{destination};
        sink.put(detail::encoded(value));
    }
    return {destination.size(), errc{}};
}

/// Writes `value`, which has a member of dynamic size, to the start of `destination` as one data item. It
/// throws `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and
/// `std::invalid_argument` for a `std::u8string` whose content is not UTF-8, for a `std::variant` that holds
/// no value and for a `std::chrono::year_month_day` that is no date of the calendar. Every struct is written
/// behind its tag. A time and a duration finer than `std::chrono::sys_seconds` are an item of RFC 9581 with
/// the whole seconds in 8 bytes and the fraction in 4 bytes; `decode` refuses a fraction of a whole second or
/// more, which `cbor::structs::decode` carries into the seconds. A `std::deque`, a `std::list` and a
/// `std::span` of const elements are written as a `std::vector` of the same elements is; a `std::span` of
/// elements is written and is not read. `destination` is a contiguous range of bytes of a fixed size that
/// outlives the call, such as a `std::array`, a C array or a `std::span`.
template <detail::output_range_of_bytes R, detail::schema_struct_of_dynamic_size T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::throw_a_length_error_unless_a_uint32_counts_the_bytes_of(value);
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    detail::put_schema(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value`, which has a member of dynamic size, to `destination` as one data item. It throws
/// `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and `std::invalid_argument`
/// for a `std::u8string` whose content is not UTF-8, for a `std::variant` that holds no value and for a
/// `std::chrono::year_month_day` that is no date of the calendar; `destination` then holds what it held
/// before. Every struct is written behind its tag. It returns the size of `destination` after the item.
template <byte B, class A, detail::schema_struct_of_dynamic_size T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    detail::throw_a_length_error_unless_a_uint32_counts_the_bytes_of(value);
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
    detail::growing_sink<B, A> sink{destination};
    detail::put_schema(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    guard.is_kept = true;
    return {destination.size(), errc{}};
}

/// Reads the data item at the start of `encoded` into `value`, and checks that each member has the type that
/// `T` states. `encoded` may be longer than the item. After an error, `value` holds `T{}`. Every struct
/// stands behind its tag, also where its tag is a `cbor::optional_tag`: a peer that sends no tag is refused.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr const decode_result decode(const R &encoded, T &value) noexcept
{
    return detail::decode_the_item_of_fixed_size<true>(detail::bytes_of(encoded), value);
}

/// Reads the data item at the start of `encoded` into `value` for a peer that the program trusts. It checks
/// only that the item lies inside `encoded`. It does not check a type: where a head is not the one that `T`
/// states, the member gets some value of its type. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr const decode_result unverified_decode(const R &encoded, T &value) noexcept
{
    return detail::decode_the_item_of_fixed_size<false>(detail::bytes_of(encoded), value);
}

/// Reads a `T` that has a text or a `std::vector` in it, and checks each type, each length and each count.
/// The members stand in the order of `T`; a message that keeps another order is refused. The bytes of a text
/// are not checked to be UTF-8. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &&encoded, T &value) = delete;

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// Reads a `T` that has a text or a `std::vector` in it for a peer that the program trusts. It checks that
/// each length and each count lies inside `encoded` and that the members stand in the order of `T`. It does
/// not check a type, and it does not check that a `std::u8string` is UTF-8. After an error, `value` holds
/// `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result unverified_decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result unverified_decode(const R &&encoded, T &value) = delete;

/// The same read into a `value` that then points into `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result unverified_decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result unverified_decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// Binds `value` to the data item at the start of `encoded`, and checks each type, each length and each count
/// of the whole item once, with no object of `T`. A key that stands twice in a set or a map is not an error
/// here. After an error, `value` holds the same error. A temporary that owns its bytes does not compile as
/// `encoded`. `at_path` with an index copies one element into an object.
template <range_of_bytes R, detail::schema_struct T>
    requires std::ranges::borrowed_range<R>
constexpr const decode_result decode(R &&encoded CBOR_CAPTURED_BY(value), view<T> &value)
{
    return detail::reader_of_a_view::read<true, T>(detail::bytes_of(encoded), value.message);
}

/// The same for a peer that the program trusts. It finds the end of the item and checks no element: a read
/// through the view that would leave the message gives the error. The items of a hostile message can lie on
/// one another, and loops inside loops then take the time of the product of their counts; `decode` refuses
/// such a message.
template <range_of_bytes R, detail::schema_struct T>
    requires std::ranges::borrowed_range<R>
constexpr const decode_result unverified_decode(R &&encoded CBOR_CAPTURED_BY(value), view<T> &value)
{
    return detail::reader_of_a_view::read<false, T>(detail::bytes_of(encoded), value.message);
}

/// Reads the one member that `path` names in a `T` at the start of `encoded` into `value`, with no read of
/// the other members: `cbor::schema::at_path<"$.cars[500].engine.cc", lot>(encoded, cc)`. A name that `T`
/// does not have does not compile. An index is checked against the count of its array. A pair of braces in
/// the place of an index, as in `"$.cars[{}].engine.cc"`, takes the index from `indices`, one for each pair
/// in the order of the path; a negative index counts from the end, and a count of indices that is not the
/// count of pairs does not compile. It checks the type
/// of each item that it reads. After an error, `value` holds `V{}`. After a success, the offset of the
/// result is the place of the member.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) &&
            (!path.selects_several_items())
constexpr const decode_result at_path(const R &encoded, V &value, const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R &&encoded, V &value, const Indices... indices) = delete;

/// The same read into a `value` that then points into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(value), V &value,
                                      const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(value), V &value,
                                      const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The read of one member for a peer that the program trusts. It checks that each place lies inside
/// `encoded` and each index against the count of its array; it does not check a type or that a
/// `std::u8string` is UTF-8.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) &&
            (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &encoded, V &value, const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &&encoded, V &value,
                                                 const Indices... indices) = delete;

/// The same read into a `value` that then points into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &encoded CBOR_CAPTURED_BY(value), V &value,
                                                 const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R encoded CBOR_CAPTURED_BY(value), V &value,
                                                 const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Calls `each` once for every item that `path` names in a `T` at the start of `encoded`, in the order of the
/// bytes: `cbor::schema::at_path<"$.cars[*].engine.cc", lot>(encoded, each)`. This form is taken where `path`
/// holds a wildcard selector (a star in brackets or after a dot) or an array slice selector
/// (`start:end:step` in brackets, each part optional, as RFC 9535 section 2.3.4 says; a negative step does
/// not compile), on a `std::vector`, a `std::deque`, a `std::list`, a `std::span` or a `std::array`. `each`
/// takes the member that `path` names: a text as a `std::string_view`, a byte string as a `std::span<const
/// std::byte>`, every other type as a reference to const, which is valid during the call only; what `each`
/// returns is ignored. It checks the type of each item that it reads. The walk goes forward only: an element
/// or a member that starts before the end of the bytes that the walk has read is an error, so the work is
/// bounded by the size of `encoded`. An element in which a `std::optional` on the way is empty, or which has
/// no element at an index of `path`, gives no call and no error. The call ends at the first error, after the
/// calls for the items before it. After a success, the offset of the result is the place of the first
/// container that a selector stands on.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
                 detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
                 (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same for a member that `each` gets as a view into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
             (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The walk for a peer that the program trusts. It checks that each place lies inside `encoded`, each index
/// and each selector against the count of its container, and that the walk goes forward only; it does not
/// check a type.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
                 detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
                 (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &&encoded, F &&each,
                                                 const Indices... indices) = delete;

/// The same for a member that `each` gets as a view into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
             (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// Overwrites the one member that `path` names in the `T` at the start of `encoded` with `member`, where the
/// bytes stand: `cbor::schema::replace_at_path<"$.engine.cc", car>(encoded, cc)`. No other byte changes, and
/// the bytes keep their size. `path` holds names of members of a fixed size and written indices into a
/// `std::array` of items, and the member that it names has a fixed size; a path through a text, a
/// `std::vector`, a `std::deque`, a `std::list`, a `std::span`, a `std::optional` or a `std::variant`, and an
/// element of a `std::array` of numbers, do not compile. `member` has the type of the member exactly. It
/// checks that the fixed part of `T` lies inside `encoded`, and the heads that the checked read of the same
/// path compares: of each struct and `std::array` on the way, and of the member; it does not check the other
/// members. After an error nothing was written. After a success, the offset of the result is the place of the
/// member. It throws `std::invalid_argument` for a `std::chrono::year_month_day` that is no date of the
/// calendar, and then nothing was written. A `std::span` of a fixed extent below the size of the fixed part
/// of `T` does not compile.
template <path_expression path, detail::schema_struct T, byte B, std::size_t N, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr const decode_result replace_at_path(std::span<B, N> encoded, const V &member)
{
    constexpr std::size_t size = detail::size_of_the_fixed_part<T>();
    constexpr std::size_t place = detail::item_at_the_path<T, path, 0>::place;
    constexpr std::size_t size_of_the_member = detail::encoded_size_of<V>();
    detail::front_and_rest<B> fixed = detail::split_at(detail::start_at(std::span<const B>{encoded}), size);
    if (!fixed.rest()) [[unlikely]]
        return {encoded.size(), errc::unexpected_end};
    detail::heads_are_compared<B, size> heads{fixed.front().template first<size>()};
    if (!detail::visit_the_heads_on_the_way<T, path, 0, 0>(heads)) [[unlikely]] {
        detail::first_place_that_fails<detail::heads_are_compared<B, size>> first_wrong_head{heads};
        detail::visit_the_heads_on_the_way<T, path, 0, 0>(first_wrong_head);
        return {first_wrong_head.found, errc::incorrect_type};
    }
    const std::array<std::byte, size_of_the_member> bytes = detail::encoded(member);
    const std::span<B, size_of_the_member> at_the_member =
        encoded.template first<size>().template subspan<place, size_of_the_member>();
    detail::copy_as(std::span<const std::byte>{bytes}, std::span<B>{at_the_member});
    return {place, errc{}};
}

/// The same for the bytes of a `std::vector`, which keeps its size.
template <path_expression path, detail::schema_struct T, byte B, class A, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr const decode_result replace_at_path(std::vector<B, A> &encoded, const V &member)
{
    return replace_at_path<path, T>(std::span<B>{encoded}, member);
}

} // namespace schema
} // namespace cbor

template <class Container>
inline constexpr bool std::ranges::disable_sized_range<cbor::detail::elements_in_place<Container>> = true;
template <class Container>
inline constexpr bool std::ranges::enable_borrowed_range<cbor::detail::elements_in_place<Container>> = true;

#undef CBOR_HAS_REFLECTION_AND_SIMD

#endif
