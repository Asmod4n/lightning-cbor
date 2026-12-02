// The members of an aggregate of the user: their count, their types, their names and a reference to each.
// This version reads them through Boost.PFR on every compiler.
// https://www.boost.org/doc/libs/release/doc/html/boost_pfr.html
#ifndef CBOR_MEMBERS_HPP
#define CBOR_MEMBERS_HPP

#include <boost/pfr.hpp>

#include <array>
#include <cstddef>
#include <string_view>

namespace cbor::detail
{

template <class T> inline constexpr std::size_t count_of_members = boost::pfr::tuple_size_v<T>;

template <std::size_t I, class T> using type_of_member = boost::pfr::tuple_element_t<I, T>;

template <std::size_t I, class T> constexpr auto &member(T &value) noexcept
{
    return boost::pfr::get<I>(value);
}

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    return boost::pfr::names_as_array<T>();
}

}

#endif
