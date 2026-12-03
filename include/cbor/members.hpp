// The members of an aggregate of the user, of a std::pair and of a std::tuple: their count, their types and a
// reference to each, and the names of the members of an aggregate. This version reads an aggregate through
// Boost.PFR on every compiler.
// https://www.boost.org/doc/libs/release/doc/html/boost_pfr.html
#ifndef CBOR_MEMBERS_HPP
#define CBOR_MEMBERS_HPP

#include <boost/pfr.hpp>

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cbor::detail
{

template <class T> inline constexpr bool is_a_pair_or_a_tuple = false;
template <class First, class Second> inline constexpr bool is_a_pair_or_a_tuple<std::pair<First, Second>> = true;
template <class... Ts> inline constexpr bool is_a_pair_or_a_tuple<std::tuple<Ts...>> = true;

template <class T> inline constexpr std::size_t count_of_members = boost::pfr::tuple_size_v<T>;
template <class First, class Second> inline constexpr std::size_t count_of_members<std::pair<First, Second>> = 2;
template <class... Ts> inline constexpr std::size_t count_of_members<std::tuple<Ts...>> = sizeof...(Ts);

template <std::size_t I, class T> struct member_type : boost::pfr::tuple_element<I, T> {
};
template <std::size_t I, class First, class Second>
struct member_type<I, std::pair<First, Second>> : std::tuple_element<I, std::pair<First, Second>> {
};
template <std::size_t I, class... Ts> struct member_type<I, std::tuple<Ts...>> : std::tuple_element<I, std::tuple<Ts...>> {
};
template <std::size_t I, class T> using type_of_member = typename member_type<I, T>::type;

template <std::size_t I, class T> constexpr auto &member(T &value) noexcept
{
    if constexpr (is_a_pair_or_a_tuple<std::remove_const_t<T>>)
        return std::get<I>(value);
    else
        return boost::pfr::get<I>(value);
}

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    return boost::pfr::names_as_array<T>();
}

}

#endif
