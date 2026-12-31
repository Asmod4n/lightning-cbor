// Which types hold a view, whose bytes are those of the message, and which types hold themselves. Each header
// that reads a value includes this one, so the answer is the same in every translation unit.
#ifndef CBOR_DETAIL_VIEWS_HPP
#define CBOR_DETAIL_VIEWS_HPP

#include "concepts.hpp"
#include "members.hpp"
#include "tags.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <class T, class... Seen> struct holds_itself : std::false_type {};
template <class T, class... Seen>
    requires(std::same_as<T, Seen> || ...)
struct holds_itself<T, Seen...> : std::true_type {};
template <class T, class... Seen>
    requires(array_of_items<T> || set<T>) && (!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : holds_itself<std::ranges::range_value_t<T>, Seen...> {};
template <map T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : std::bool_constant<holds_itself<typename T::key_type, Seen...>::value ||
                                                     holds_itself<typename T::mapped_type, Seen...>::value> {
};
template <class T, class... Seen>
struct holds_itself<std::optional<T>, Seen...> : holds_itself<T, Seen...> {};
template <class T, tag_of_the_type Tag, class... Seen>
struct holds_itself<basic_tagged_item<T, Tag>, Seen...> : holds_itself<T, Seen...> {};
template <class... Ts, class... Seen>
struct holds_itself<std::variant<Ts...>, Seen...>
    : std::bool_constant<(holds_itself<Ts, Seen...>::value || ...)> {};
template <class First, class Second, class... Seen>
struct holds_itself<std::pair<First, Second>, Seen...>
    : std::bool_constant<holds_itself<First, Seen...>::value || holds_itself<Second, Seen...>::value> {};
template <class... Ts, class... Seen>
struct holds_itself<std::tuple<Ts...>, Seen...>
    : std::bool_constant<(holds_itself<Ts, Seen...>::value || ...)> {};
template <class T, class Indices, class... Seen> struct a_member_holds;
template <class T, std::size_t... I, class... Seen>
struct a_member_holds<T, std::index_sequence<I...>, Seen...>
    : std::bool_constant<(holds_itself<type_of_member<I, T>, T, Seen...>::value || ...)> {};
template <structure T, class... Seen>
    requires(!(std::same_as<T, Seen> || ...))
struct holds_itself<T, Seen...> : a_member_holds<T, std::make_index_sequence<count_of_members<T>>, Seen...> {
};

template <class T> struct views_in : std::bool_constant<std::ranges::view<T>> {};
template <span_that_is_written T> struct views_in<T> : std::false_type {};
template <class T>
    requires is_a_vector<T> || is_a_deque_or_a_list<T>
struct views_in<T> : views_in<std::ranges::range_value_t<T>> {};
template <map T>
struct views_in<T>
    : std::bool_constant<views_in<typename T::key_type>::value || views_in<typename T::mapped_type>::value> {
};

#if defined(__SIZEOF_INT128__)
template <> struct views_in<bignum> : std::true_type {};
#endif
template <class E, std::size_t N> struct views_in<std::array<E, N>> : views_in<E> {};
template <class... Ts>
struct views_in<std::variant<Ts...>> : std::bool_constant<(views_in<Ts>::value || ...)> {};
template <class T>
    requires std::same_as<typename T::key_type, typename T::value_type>
struct views_in<T> : views_in<typename T::key_type> {};
template <class T, tag_of_the_type Tag> struct views_in<basic_tagged_item<T, Tag>> : views_in<T> {};
template <class First, class Second>
struct views_in<std::pair<First, Second>>
    : std::bool_constant<views_in<First>::value || views_in<Second>::value> {};
template <class... Ts>
struct views_in<std::tuple<Ts...>> : std::bool_constant<(views_in<Ts>::value || ...)> {};
template <class T> struct views_in<std::optional<T>> : views_in<T> {};
template <class T, class Indices> struct views_in_a_member;
template <class T, std::size_t... I>
struct views_in_a_member<T, std::index_sequence<I...>>
    : std::bool_constant<(views_in<type_of_member<I, T>>::value || ...)> {};
template <structure T>
struct views_in<T> : std::conditional_t<holds_itself<T>::value, std::false_type,
                                        views_in_a_member<T, std::make_index_sequence<count_of_members<T>>>> {
};

template <class T> inline constexpr bool holds_a_view = views_in<T>::value;

template <class R>
concept message_that_ends_or_changes =
    range_of_bytes<std::remove_reference_t<R>> && (!std::ranges::view<std::remove_cvref_t<R>>) &&
    !(std::is_lvalue_reference_v<R> && std::is_const_v<std::remove_reference_t<R>>);

template <class R>
concept message_that_owns_its_bytes = range_of_bytes<R> && !std::ranges::view<R>;

template <class R>
concept message_for_views = message_that_owns_its_bytes<R> || std::ranges::borrowed_range<R>;

} // namespace cbor::detail

#endif
