// The members of a struct or a class of the user, of a std::pair and of a std::tuple: their count, their types
// and a reference to each, the names of the members, and the tag that the type names (RFC 8949, section 3.4).
// Where the compiler has reflection, the public members are read through std::meta. Everywhere else an
// aggregate is read through Boost.PFR.
// https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2996r13.html
// https://www.boost.org/doc/libs/release/doc/html/boost_pfr.html
#ifndef CBOR_MEMBERS_HPP
#define CBOR_MEMBERS_HPP

#include "core.hpp"

#if defined(__cpp_impl_reflection)
#include <meta>
#else
#include <boost/pfr.hpp>
#endif

#include <array>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor::detail
{

template <class T> inline constexpr bool is_a_pair_or_a_tuple = false;
template <class First, class Second> inline constexpr bool is_a_pair_or_a_tuple<std::pair<First, Second>> = true;
template <class... Ts> inline constexpr bool is_a_pair_or_a_tuple<std::tuple<Ts...>> = true;

#if defined(__cpp_impl_reflection)

template <class T> consteval std::vector<std::meta::info> list_the_public_members()
{
    static_assert(std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty(),
                  "cbor: a struct with a base class is not read");
    return std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged());
}

template <class T> inline constexpr auto public_members_of = std::define_static_array(list_the_public_members<T>());

template <class T> inline constexpr std::size_t count_of_members = public_members_of<T>.size();

template <std::size_t I, class T> struct member_type {
    using type = typename[:std::meta::type_of(public_members_of<T>[I]):];
};

template <class T>
inline constexpr std::size_t count_of_annotated_tags =
    std::meta::annotations_of_with_type(^^T, ^^cbor::tag).size();

template <class T> consteval cbor::tag annotated_tag()
{
    return std::meta::extract<cbor::tag>(std::meta::annotations_of_with_type(^^T, ^^cbor::tag)[0]);
}

#else

template <class T> inline constexpr std::size_t count_of_members = boost::pfr::tuple_size_v<T>;

template <std::size_t I, class T> struct member_type : boost::pfr::tuple_element<I, T> {
};

template <class T> inline constexpr std::size_t count_of_annotated_tags = 0;

#endif

template <class First, class Second> inline constexpr std::size_t count_of_members<std::pair<First, Second>> = 2;
template <class... Ts> inline constexpr std::size_t count_of_members<std::tuple<Ts...>> = sizeof...(Ts);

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
#if defined(__cpp_impl_reflection)
        return value.[:public_members_of<std::remove_const_t<T>>[I]:];
#else
        return boost::pfr::get<I>(value);
#endif
}

#if defined(__cpp_impl_reflection)

template <class T, std::size_t... I>
constexpr std::array<std::string_view, sizeof...(I)> names_of_the_members_at(std::index_sequence<I...>) noexcept
{
    return {std::string_view{std::define_static_string(std::meta::identifier_of(public_members_of<T>[I]))}...};
}

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    return names_of_the_members_at<T>(std::make_index_sequence<count_of_members<T>>{});
}

#else

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    return boost::pfr::names_as_array<T>();
}

#endif

template <class T>
concept has_a_static_member_tag = requires {
    &T::tag;
    requires !std::is_member_pointer_v<decltype(&T::tag)>;
};

template <class T>
concept has_a_tag_from_outside = std::same_as<decltype(cbor::tag_of<T>), const cbor::tag>;

template <structure T>
inline constexpr std::size_t count_of_the_ways_that_name_the_tag =
    (has_a_static_member_tag<T> ? 1U : 0U) + (has_a_tag_from_outside<T> ? 1U : 0U) + count_of_annotated_tags<T>;

template <class T>
concept struct_that_names_a_tag = structure<T> && count_of_the_ways_that_name_the_tag<T> != 0;

// The tag number of a struct or a class. A type that names no tag does not compile, and a type that names
// its tag more than once does not compile.
template <structure T> constexpr std::uint64_t tag_number_of_the_struct() noexcept
{
    static_assert(count_of_the_ways_that_name_the_tag<T> != 0,
                  "cbor: a struct or a class with no tag is not processed: name its tag with a static member "
                  "`static constexpr cbor::tag tag{number};`, with the annotation `[[=cbor::tag{number}]]`, or "
                  "with a specialisation of cbor::tag_of");
    static_assert(count_of_the_ways_that_name_the_tag<T> <= 1, "cbor: a struct or a class names its tag once");
    if constexpr (has_a_static_member_tag<T>) {
        static_assert(std::same_as<decltype(T::tag), const cbor::tag>,
                      "cbor: the static member tag of a struct has the type const cbor::tag");
        static_assert(is_a_tag_for_the_user(T::tag.number),
                      "cbor: this tag belongs to a type of the standard library, or the registry forbids it");
        return T::tag.number;
    } else if constexpr (has_a_tag_from_outside<T>) {
        static_assert(is_a_tag_for_the_user(cbor::tag_of<T>.number),
                      "cbor: this tag belongs to a type of the standard library, or the registry forbids it");
        return cbor::tag_of<T>.number;
    } else {
#if defined(__cpp_impl_reflection)
        static_assert(is_a_tag_for_the_user(annotated_tag<T>().number),
                      "cbor: this tag belongs to a type of the standard library, or the registry forbids it");
        return annotated_tag<T>().number;
#else
        return 0;
#endif
    }
}

}

#endif
