// The layout of a type of cbor::schema: the size and the place of each item, known at compile time.
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_DETAIL_SCHEMA_LAYOUT_HPP
#define CBOR_DETAIL_SCHEMA_LAYOUT_HPP

#include "head_write.hpp"
#include "members.hpp"
#include "times.hpp"
#include "typed_array.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <list>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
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

template <major_type Major>
inline constexpr std::uint8_t initial_byte_before_a_count_of_four_bytes =
    to_uint8(head_in_native_width(Major, std::uint32_t{0}).front());

template <class T>
inline constexpr major_type major_type_of_the_container =
    typed_vector<T> ? major_type::byte_string : (map<T> ? major_type::map : major_type::array);

inline constexpr auto head_of_an_array_of_two = head_on_the_wire<major_type::array, 2>;
inline constexpr std::size_t size_before_the_jump_table = head_of_an_array_of_two.size() + size_of_an_offset;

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

inline constexpr std::size_t size_of_the_heads_of_a_variant =
    rfc8949::size_of_initial_byte + rfc8949::size_of_initial_byte + sizeof(std::uint8_t);
inline constexpr std::size_t place_of_the_index_of_a_variant = rfc8949::size_of_initial_byte;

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

} // namespace cbor::detail

#endif
