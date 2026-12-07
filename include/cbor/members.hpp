// The members of a struct or a class of the user, of a std::pair and of a std::tuple: their count, their types
// and a reference to each, the names of the members, and the tag that the type names (RFC 8949, section 3.4).
// Where the compiler has reflection, the public members are read through std::meta. Everywhere else an
// aggregate is read through Boost.PFR. A class that lists its members with CBOR_DEFINE_TYPE_INTRUSIVE is read
// through that list in both cases.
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

#define CBOR_PARENS ()
#define CBOR_EXPAND(...) CBOR_EXPAND4(CBOR_EXPAND4(CBOR_EXPAND4(CBOR_EXPAND4(__VA_ARGS__))))
#define CBOR_EXPAND4(...) CBOR_EXPAND3(CBOR_EXPAND3(CBOR_EXPAND3(CBOR_EXPAND3(__VA_ARGS__))))
#define CBOR_EXPAND3(...) CBOR_EXPAND2(CBOR_EXPAND2(CBOR_EXPAND2(CBOR_EXPAND2(__VA_ARGS__))))
#define CBOR_EXPAND2(...) CBOR_EXPAND1(CBOR_EXPAND1(CBOR_EXPAND1(CBOR_EXPAND1(__VA_ARGS__))))
#define CBOR_EXPAND1(...) __VA_ARGS__
#define CBOR_FOR_EACH(macro, type, ...) __VA_OPT__(CBOR_EXPAND(CBOR_FOR_EACH_HELPER(macro, type, __VA_ARGS__)))
#define CBOR_FOR_EACH_HELPER(macro, type, first, ...)                                                                  \
    macro(type, first) __VA_OPT__(CBOR_FOR_EACH_AGAIN CBOR_PARENS(macro, type, __VA_ARGS__))
#define CBOR_FOR_EACH_AGAIN() CBOR_FOR_EACH_HELPER
#define CBOR_ONE_MORE_MEMBER(type, member) +1
#define CBOR_REFLECTION_OF_THE_MEMBER(type, member) ^^type::member,
#define CBOR_POINTER_TO_THE_MEMBER(type, member) &type::member,
#define CBOR_NAME_OF_THE_MEMBER(type, member) ::std::string_view{#member},

#if defined(__cpp_impl_reflection)

/// Lists the members of a class that go to the wire, for a class that is no aggregate: one with private
/// members, a constructor or a base class. It stands anywhere in the class: `class person { std::uint32_t id;
/// std::string name; CBOR_DEFINE_TYPE_INTRUSIVE(person, id, name) };`. The class is then read and written as a
/// struct with those members. A member that the list does not name stays as it is. Each name is a non-static
/// data member of the class itself that is no bit-field, no reference and not const, and no member of an
/// anonymous union. cbor::schema does not take such a class.
#define CBOR_DEFINE_TYPE_INTRUSIVE(type, ...)                                                                          \
    friend consteval auto cbor_members_of(::std::type_identity<type>)                                                 \
    {                                                                                                                  \
        return ::std::array<::std::meta::info, ::std::size_t{0} CBOR_FOR_EACH(CBOR_ONE_MORE_MEMBER, type, __VA_ARGS__)>{ \
            CBOR_FOR_EACH(CBOR_REFLECTION_OF_THE_MEMBER, type, __VA_ARGS__)};                                         \
    }

#else

/// Lists the members of a class that go to the wire, for a class that is no aggregate: one with private
/// members, a constructor or a base class. It stands anywhere in the class: `class person { std::uint32_t id;
/// std::string name; CBOR_DEFINE_TYPE_INTRUSIVE(person, id, name) };`. The class is then read and written as a
/// struct with those members. A member that the list does not name stays as it is. Each name is a non-static
/// data member of the class itself that is no bit-field, no reference and not const. The macro must not name a
/// member of an anonymous union: a compiler with no reflection cannot refuse it, and reading such a member can
/// read an object that is not alive. cbor::schema does not take such a class.
#define CBOR_DEFINE_TYPE_INTRUSIVE(type, ...)                                                                          \
    friend constexpr auto cbor_members_of(::std::type_identity<type>) noexcept                                        \
    {                                                                                                                  \
        return ::cbor::detail::listed_members{                                                                         \
            ::std::tuple{CBOR_FOR_EACH(CBOR_POINTER_TO_THE_MEMBER, type, __VA_ARGS__)},                               \
            ::std::array<::std::string_view, ::std::size_t{0} CBOR_FOR_EACH(CBOR_ONE_MORE_MEMBER, type, __VA_ARGS__)>{ \
                CBOR_FOR_EACH(CBOR_NAME_OF_THE_MEMBER, type, __VA_ARGS__)}};                                          \
    }

#endif

namespace cbor::detail
{

#if defined(__cpp_impl_reflection)

template <class T> consteval bool every_listed_member_is_of_the_class_itself()
{
    return std::ranges::all_of(cbor_members_of(std::type_identity<T>{}), [](std::meta::info member) {
        return std::meta::is_nonstatic_data_member(member) && std::meta::parent_of(member) == ^^T;
    });
}

template <class T> consteval bool every_listed_member_is_filled()
{
    return std::ranges::all_of(cbor_members_of(std::type_identity<T>{}), [](std::meta::info member) {
        return !std::meta::is_bit_field(member) && !std::meta::is_const_type(std::meta::type_of(member)) &&
               !std::meta::is_reference_type(std::meta::type_of(member));
    });
}

template <class T> consteval bool every_member_is_listed_once()
{
    const auto listed = cbor_members_of(std::type_identity<T>{});
    return std::ranges::all_of(listed, [&](std::meta::info member) { return std::ranges::count(listed, member) == 1; });
}

template <class T> consteval std::vector<std::meta::info> list_the_public_members()
{
    if constexpr (lists_its_members<T>) {
        static_assert(every_listed_member_is_of_the_class_itself<T>(),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names a non-static data member of the class itself: no member of a base "
                  "class, no member of an anonymous union and no static member");
        static_assert(every_listed_member_is_filled<T>(),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names no const member, no reference and no bit-field: decode fills each "
                  "member");
        static_assert(every_member_is_listed_once<T>(),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names each member once");
        return std::vector<std::meta::info>(std::from_range, cbor_members_of(std::type_identity<T>{}));
    } else {
        static_assert(std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty(),
                      "cbor: a struct with a base class is not read");
        return std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged());
    }
}

template <class T> inline constexpr auto public_members_of = std::define_static_array(list_the_public_members<T>());

template <class T> inline constexpr std::size_t count_of_members = public_members_of<T>.size();

template <std::size_t I, class T> struct member_type {
    using type = typename[:std::meta::type_of(public_members_of<T>[I]):];
};

template <class T>
inline constexpr std::size_t count_of_annotated_tags =
    std::meta::annotations_of_with_type(^^T, ^^cbor::tag).size();

#else

template <class Pointers, std::size_t Count> struct listed_members {
    Pointers pointers;
    std::array<std::string_view, Count> names;
};

template <class P> struct class_and_type_of_a_member {
};
template <class M, class C> struct class_and_type_of_a_member<M C::*> {
    using class_type = C;
    using type = M;
};

template <class T, class P>
inline constexpr bool is_a_member_of_the_class_itself =
    std::is_member_object_pointer_v<P> && requires {
        requires std::same_as<typename class_and_type_of_a_member<P>::class_type, T>;
    };

template <class T, class... Ps>
constexpr bool every_listed_member_is_of_the_class_itself(const std::tuple<Ps...> &) noexcept
{
    return (is_a_member_of_the_class_itself<T, Ps> && ...);
}

template <class... Ps> constexpr bool every_listed_member_is_filled(const std::tuple<Ps...> &) noexcept
{
    return (!std::is_const_v<typename class_and_type_of_a_member<Ps>::type> && ...);
}

template <std::size_t Count> constexpr bool every_member_is_listed_once(const std::array<std::string_view, Count> &names)
{
    return std::ranges::all_of(names, [&](std::string_view name) { return std::ranges::count(names, name) == 1; });
}

template <lists_its_members T> constexpr auto the_listed_members_of() noexcept
{
    constexpr auto listed = cbor_members_of(std::type_identity<T>{});
    static_assert(every_listed_member_is_of_the_class_itself<T>(listed.pointers),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names a non-static data member of the class itself: no member of a base "
                  "class, no member of an anonymous union and no static member");
    static_assert(every_listed_member_is_filled(listed.pointers),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names no const member, no reference and no bit-field: decode fills each "
                  "member");
    static_assert(every_member_is_listed_once(listed.names),
                  "cbor: CBOR_DEFINE_TYPE_INTRUSIVE names each member once");
    return listed;
}

template <class T> constexpr std::size_t count_the_members() noexcept
{
    if constexpr (lists_its_members<T>)
        return the_listed_members_of<T>().names.size();
    else
        return boost::pfr::tuple_size_v<T>;
}

template <class T> inline constexpr std::size_t count_of_members = count_the_members<T>();

template <std::size_t I, class T> struct member_type : boost::pfr::tuple_element<I, T> {
};
template <std::size_t I, lists_its_members T> struct member_type<I, T> {
    using type = typename class_and_type_of_a_member<
        std::tuple_element_t<I, decltype(the_listed_members_of<T>().pointers)>>::type;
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
    if constexpr (lists_its_members<std::remove_const_t<T>>)
        return value.*std::get<I>(the_listed_members_of<std::remove_const_t<T>>().pointers);
    else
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
    if constexpr (lists_its_members<T>)
        return the_listed_members_of<T>().names;
    else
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
    (has_a_static_member_tag<T> ? 1U : 0U) + (has_a_tag_from_outside<T> ? 1U : 0U);

template <structure T> constexpr bool the_struct_names_a_tag() noexcept
{
    static_assert(count_of_annotated_tags<T> == 0,
                  "cbor: an annotation names no tag, because a compiler with no reflection cannot read it: name "
                  "the tag with a static member or with a specialisation of cbor::tag_of");
    return count_of_the_ways_that_name_the_tag<T> != 0;
}

template <class T>
concept struct_that_names_a_tag = structure<T> && the_struct_names_a_tag<T>();

// The tag number of a struct or a class. A type that names no tag does not compile, and a type that names
// its tag more than once does not compile.
template <structure T> constexpr std::uint64_t tag_number_of_the_struct() noexcept
{
    static_assert(the_struct_names_a_tag<T>(),
                  "cbor: a struct or a class with no tag is not processed: name its tag with a static member "
                  "`static constexpr cbor::tag tag{number};` or with a specialisation of cbor::tag_of");
    static_assert(count_of_the_ways_that_name_the_tag<T> <= 1, "cbor: a struct or a class names its tag once");
    if constexpr (has_a_static_member_tag<T>) {
        static_assert(std::same_as<decltype(T::tag), const cbor::tag>,
                      "cbor: the static member tag of a struct has the type const cbor::tag");
        static_assert(is_a_tag_for_the_user(T::tag.number),
                      "cbor: this tag belongs to a type of the standard library, or the registry forbids it");
        return T::tag.number;
    } else {
        static_assert(is_a_tag_for_the_user(cbor::tag_of<T>.number),
                      "cbor: this tag belongs to a type of the standard library, or the registry forbids it");
        return cbor::tag_of<T>.number;
    }
}

}

#endif
