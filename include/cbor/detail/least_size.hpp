// The least count of bytes that an item of a type takes on the wire.
#ifndef CBOR_DETAIL_LEAST_SIZE_HPP
#define CBOR_DETAIL_LEAST_SIZE_HPP

#include "head_write.hpp"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <class T> consteval std::size_t least_size_on_the_wire() noexcept;
template <class T>
    requires std::is_class_v<T>
consteval std::size_t least_size_of_a_structure() noexcept;

constexpr std::size_t least_size_of_the_tag(tag_of_the_type tag) noexcept
{
    if (tag.requirement == tag_requirement::tag)
        return head_in_shortest_form(major_type::tag, tag.number).size;
    return 0;
}

template <class... Ts>
consteval std::size_t least_size_of_the_alternatives(std::type_identity<std::variant<Ts...>>) noexcept
{
    return std::ranges::min({least_size_on_the_wire<Ts>()...});
}

template <class C, tag_of_the_type Tag>
consteval std::size_t least_size_of_a_tagged_item(std::type_identity<basic_tagged_item<C, Tag>>) noexcept
{
    return least_size_of_the_tag(Tag) + least_size_on_the_wire<C>();
}

template <class T, std::size_t... I>
consteval std::size_t least_size_of_the_elements(std::index_sequence<I...>) noexcept
{
    return (std::size_t{} + ... + least_size_on_the_wire<std::tuple_element_t<I, T>>());
}

template <class T> consteval std::size_t least_size_on_the_wire() noexcept
{
    if constexpr (structure<T>) {
        return least_size_of_a_structure<T>();
    } else if constexpr (is_a_variant<T>) {
        return least_size_of_the_alternatives(std::type_identity<T>{});
    } else if constexpr (is_a_tagged_item<T>) {
        return least_size_of_a_tagged_item(std::type_identity<T>{});
    } else if constexpr (tagged_standard_type<T>) {
        return head_in_shortest_form(major_type::tag, tag_of_the_standard_type<T>).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (enumeration_that_names_a_tag<T>) {
        return least_size_of_the_tag(tag_of_the_enumeration<T>()) + rfc8949::size_of_initial_byte;
    } else if constexpr (is_an_extended_time<T>) {
        return head_in_shortest_form(major_type::tag, tag_of_an_epoch_based_time).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (duration_of_rfc9581<T>) {
        return head_in_shortest_form(major_type::tag, tag_of_the_extended_type<T>).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (type_with_tags_of_its_own<T>) {
        return head_in_shortest_form(major_type::tag, std::ranges::min(tags_of_its_own<T>)).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (byte_string_of_fixed_size<T>) {
        return head_in_shortest_form(major_type::byte_string, std::tuple_size_v<T>).size +
               std::tuple_size_v<T>;
    } else if constexpr (std_array_of_numbers<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               std::tuple_size_v<T> * rfc8949::size_of_initial_byte;
    } else if constexpr (std_array<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               std::tuple_size_v<T> * least_size_on_the_wire<std::ranges::range_value_t<T>>();
    } else if constexpr (tuple_of_items<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               least_size_of_the_elements<T>(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        static_assert(is_an_optional<T> || scalar<T> || character<T> || string<T> || enumeration<T> ||
                          array_of_any_count<T> || typed_array_that_is_read<T> || set<T> || map<T> ||
                          is_the_bignum<T> || integer_of_128_bits<T> || big_integer_of_a_library<T> ||
                          is_the_data_item<T>,
                      "cbor: each kind of item names the least size it takes on the wire");
        return rfc8949::size_of_initial_byte;
    }
}

} // namespace cbor::detail

#endif
