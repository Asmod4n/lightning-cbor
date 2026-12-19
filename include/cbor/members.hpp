// The members of a struct or a class of the user, of a std::pair and of a std::tuple: their count, their
// types and a reference to each, the names of the members, and the tag that the type names (RFC 8949,
// section 3.4). Where the compiler has reflection, the public members are read through std::meta. Everywhere
// else an aggregate is read through Boost.PFR. A class with a cbor::describe_members is read through that
// description in both cases. https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p2996r13.html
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
#include <optional>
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
#define CBOR_FOR_EACH(macro, type, ...)                                                                      \
    __VA_OPT__(CBOR_EXPAND(CBOR_FOR_EACH_HELPER(macro, type, __VA_ARGS__)))
#define CBOR_FOR_EACH_HELPER(macro, type, first, ...)                                                        \
    macro(type, first) __VA_OPT__(CBOR_FOR_EACH_AGAIN CBOR_PARENS(macro, type, __VA_ARGS__))
#define CBOR_FOR_EACH_AGAIN() CBOR_FOR_EACH_HELPER
#define CBOR_JOIN_OF(first, second) first##second
#define CBOR_JOIN(first, second) CBOR_JOIN_OF(first, second)
#define CBOR_STRING_OF(...) #__VA_ARGS__
#define CBOR_STRING(...) CBOR_STRING_OF(__VA_ARGS__)
#define CBOR_SECOND_OF(first, second, ...) second
#define CBOR_SECOND(...) CBOR_SECOND_OF(__VA_ARGS__)
#define CBOR_PROBE_OF_AN_ENTRY(...) ~, 1
#define CBOR_HAS_A_TAG(entry) CBOR_SECOND(CBOR_PROBE_OF_AN_ENTRY entry, 0, ~)
#define CBOR_MEMBER_PART(member, ...) member
#define CBOR_TAG_PARTS(member, ...) __VA_ARGS__
#define CBOR_NAME_OF_THE_ENTRY_0(entry) entry
#define CBOR_NAME_OF_THE_ENTRY_1(entry) CBOR_MEMBER_PART entry
#define CBOR_NAME_OF_THE_ENTRY(entry) CBOR_JOIN(CBOR_NAME_OF_THE_ENTRY_, CBOR_HAS_A_TAG(entry))(entry)
#define CBOR_TAG_OF_THE_ENTRY_0(entry)                                                                       \
    ::std::optional<::cbor::detail::tag_of_the_type> {}
#define CBOR_TAG_OF_THE_ENTRY_1(entry) ::cbor::detail::tag_of_an_entry(CBOR_TAG_PARTS entry)
#define CBOR_CHECK_THE_ENTRY_0(entry)
#define CBOR_CHECK_THE_ENTRY_1(entry)                                                                        \
    static_assert(::cbor::detail::count_of_the_tag_parts(CBOR_TAG_PARTS entry) == 1,                         \
                  "cbor: an entry with a tag is (member, tag): one member and one tag in parentheses");      \
    static_assert(                                                                                           \
        ::cbor::detail::is_a_tag_of_an_entry(CBOR_TAG_PARTS entry),                                          \
        "cbor: this tag belongs to a type of the standard library, the registry forbids it, or it is "       \
        "negative");
#define CBOR_ONE_MORE_MEMBER(type, entry) +1
#define CBOR_POINTER_TO_THE_MEMBER(type, entry) &type::CBOR_NAME_OF_THE_ENTRY(entry),
#define CBOR_NAME_OF_THE_MEMBER(type, entry) ::std::string_view{CBOR_STRING(CBOR_NAME_OF_THE_ENTRY(entry))},
#define CBOR_TAG_OF_THE_MEMBER(type, entry) CBOR_JOIN(CBOR_TAG_OF_THE_ENTRY_, CBOR_HAS_A_TAG(entry))(entry),
#define CBOR_CHECK_THE_ENTRY(type, entry) CBOR_JOIN(CBOR_CHECK_THE_ENTRY_, CBOR_HAS_A_TAG(entry))(entry)
#define CBOR_NAMES_AND_TAGS_OF_THE_ENTRIES(type, ...)                                                        \
    static constexpr ::std::array<::std::string_view,                                                        \
                                  ::std::size_t{0} CBOR_FOR_EACH(CBOR_ONE_MORE_MEMBER, type, __VA_ARGS__)>   \
        names{CBOR_FOR_EACH(CBOR_NAME_OF_THE_MEMBER, type, __VA_ARGS__)};                                    \
    static constexpr ::std::array<::std::optional<::cbor::detail::tag_of_the_type>,                          \
                                  ::std::size_t{0} CBOR_FOR_EACH(CBOR_ONE_MORE_MEMBER, type, __VA_ARGS__)>   \
        tags{CBOR_FOR_EACH(CBOR_TAG_OF_THE_MEMBER, type, __VA_ARGS__)};                                      \
    CBOR_FOR_EACH(CBOR_CHECK_THE_ENTRY, type, __VA_ARGS__)

/// Writes the cbor::describe_members of `type`: its tag alone. `CBOR_DEFINE_TYPE(colour, 1502);` gives an
/// enumeration a tag: on the wire the tag and then the integer of its underlying type (RFC 8949,
/// section 3.4). `CBOR_DEFINE_TYPE(point, 1500);` gives an aggregate a tag: the tag and then the map of the
/// members that the library finds. The tag is a number or a `cbor::optional_tag{number}`; `cbor::untagged`
/// does not compile here, because a type with no description has no tag. Another type does not compile here;
/// a class that is no aggregate lists its members with `CBOR_DEFINE_TYPE_MEMBERS`. It stands outside every
/// namespace, in the header of the type, before the first use of the type with the library. A type whose name
/// holds a comma needs an alias.
#define CBOR_DEFINE_TYPE(type, tag_argument)                                                                 \
    template <> struct cbor::describe_members<type> {                                                        \
        static_assert(                                                                                       \
            ::cbor::detail::enumeration_or_aggregate<type>,                                                  \
            "cbor: CBOR_DEFINE_TYPE takes an enumeration or an aggregate that is no range and no tuple; "    \
            "a class that is no aggregate lists its members with CBOR_DEFINE_TYPE_MEMBERS");                 \
        static constexpr auto tag{tag_argument};                                                             \
        static_assert(                                                                                       \
            !::std::same_as<decltype(tag), const ::cbor::untagged_t>,                                        \
            "cbor: CBOR_DEFINE_TYPE with cbor::untagged changes nothing: a type with no description has "    \
            "no tag");                                                                                       \
        static_assert(                                                                                       \
            ::cbor::detail::is_a_tag_argument(tag),                                                          \
            "cbor: this tag belongs to a type of the standard library, the registry forbids it, or it is "   \
            "negative");                                                                                     \
    }

/// Writes the cbor::describe_members of `type`: its tag, and the listed members, each under its own name.
/// `CBOR_DEFINE_TYPE_MEMBERS(person, 1501, id, name);` tags any class and names the members that go to the
/// wire. The tag is a number, a `cbor::optional_tag{number}` or `cbor::untagged`, for a map with no tag. An
/// entry `(member, tag)` in the list gives the member a tag: a number or a `cbor::optional_tag{number}`
/// stands outside the tag of the member's type, and `cbor::untagged` takes away the tag of a struct, an
/// enumeration or a `cbor::tagged_item`. An empty `std::optional` member has no key, and so no tag.
/// cbor::schema takes no entry. The list holds one name or more; a type with no list takes
/// `CBOR_DEFINE_TYPE`. It stands outside every namespace, in the header of the class, before the first use of
/// the class with the library. Each name is a public non-static data member of the class itself. The list
/// takes up to 342 names. A type whose name holds a comma needs an alias. One use describes one instance of a
/// class template. The macro must not name a member of an anonymous union: a compiler with no reflection
/// cannot refuse it, and reading such a member can read an object that is not alive.
#define CBOR_DEFINE_TYPE_MEMBERS(type, tag_argument, ...)                                                    \
    template <> struct cbor::describe_members<type> {                                                        \
        static_assert(false __VA_OPT__(|| true),                                                             \
                      "cbor: CBOR_DEFINE_TYPE_MEMBERS lists one member or more; a type with no list takes "  \
                      "CBOR_DEFINE_TYPE(type, tag)");                                                        \
        static constexpr auto tag{tag_argument};                                                             \
        static_assert(                                                                                       \
            ::cbor::detail::is_a_tag_argument(tag),                                                          \
            "cbor: this tag belongs to a type of the standard library, the registry forbids it, or it is "   \
            "negative");                                                                                     \
        __VA_OPT__(static constexpr ::std::tuple pointers{                                                   \
            CBOR_FOR_EACH(CBOR_POINTER_TO_THE_MEMBER, type, __VA_ARGS__)};                                   \
                   CBOR_NAMES_AND_TAGS_OF_THE_ENTRIES(type, __VA_ARGS__))                                    \
    }

/// Writes the cbor::describe_members of `type`: its tag, and the listed members as the elements of an array,
/// in the listed order (RFC 8949, section 3.1). `CBOR_DEFINE_TYPE_ELEMENTS(cose_sign1,
/// cbor::optional_tag{18}, protected_header, unprotected_header, payload, signature);` writes a struct as
/// COSE_Sign1 (RFC 9052, section 4.2). Every element stands in its place: an empty `std::optional` is null,
/// with no tag of its entry. A read takes an array of exactly as many items. The tag, the list and its
/// entries follow the rules of `CBOR_DEFINE_TYPE_MEMBERS`.
#define CBOR_DEFINE_TYPE_ELEMENTS(type, tag_argument, ...)                                                   \
    template <> struct cbor::describe_members<type> {                                                        \
        static_assert(false __VA_OPT__(|| true),                                                             \
                      "cbor: CBOR_DEFINE_TYPE_ELEMENTS lists one member or more; a type with no list takes " \
                      "CBOR_DEFINE_TYPE(type, tag)");                                                        \
        static constexpr auto tag{tag_argument};                                                             \
        static_assert(                                                                                       \
            ::cbor::detail::is_a_tag_argument(tag),                                                          \
            "cbor: this tag belongs to a type of the standard library, the registry forbids it, or it is "   \
            "negative");                                                                                     \
        __VA_OPT__(static constexpr ::std::tuple elements{                                                   \
            CBOR_FOR_EACH(CBOR_POINTER_TO_THE_MEMBER, type, __VA_ARGS__)};                                   \
                   CBOR_NAMES_AND_TAGS_OF_THE_ENTRIES(type, __VA_ARGS__))                                    \
    }

namespace cbor::detail
{

template <class... A> consteval std::size_t count_of_the_tag_parts(const A &...) noexcept
{
    return sizeof...(A);
}

template <class... A> consteval bool is_a_tag_of_an_entry(const A &...argument) noexcept
{
    return sizeof...(A) != 1 || (is_a_tag_argument(argument) && ...);
}

template <class... A> consteval std::optional<tag_of_the_type> tag_of_an_entry(const A &...argument) noexcept
{
    if constexpr (sizeof...(A) == 1 && (kind_of_tag_argument<A> && ...)) {
        if ((is_a_tag_argument(argument) && ...))
            return tag_of(argument...);
    }
    return std::nullopt;
}

template <class P> struct class_and_type_of_a_member {};
template <class M, class C> struct class_and_type_of_a_member<M C::*> {
    using class_type = C;
    using type = M;
};

template <class T, class P>
inline constexpr bool is_a_data_member_of_the_class_itself = std::is_member_object_pointer_v<P> && requires {
    requires std::same_as<typename class_and_type_of_a_member<P>::class_type, T>;
};

template <class T, class... Ps>
constexpr bool every_pointer_is_a_data_member_of_the_class_itself(const std::tuple<Ps...> &) noexcept
{
    return (is_a_data_member_of_the_class_itself<T, Ps> && ...);
}

template <class... Ps> constexpr bool no_described_member_is_const(const std::tuple<Ps...> &) noexcept
{
    return (!std::is_const_v<typename class_and_type_of_a_member<Ps>::type> && ...);
}

template <class P, class Q> constexpr bool is_the_same_member(P one, Q other) noexcept
{
    if constexpr (std::same_as<P, Q>)
        return one == other;
    else
        return false;
}

template <std::size_t First, class Pointers, std::size_t... I>
constexpr bool no_later_pointer_is_the_same(const Pointers &pointers, std::index_sequence<I...>) noexcept
{
    return ((I <= First || !is_the_same_member(std::get<First>(pointers), std::get<I>(pointers))) && ...);
}

template <class Pointers, std::size_t... I>
constexpr bool each_pointer_stands_once(const Pointers &pointers, std::index_sequence<I...>) noexcept
{
    return (no_later_pointer_is_the_same<I>(pointers, std::index_sequence<I...>{}) && ...);
}

template <class Names> constexpr bool each_name_stands_once(const Names &names)
{
    std::vector<std::string_view> sorted(std::from_range, names);
    std::ranges::sort(sorted);
    return std::ranges::adjacent_find(sorted) == sorted.end();
}

#if defined(__cpp_impl_reflection)

template <class T, class P> consteval bool is_the_address_of_a_public_member(P pointer)
{
    bool found = false;
    template for (constexpr std::meta::info one : std::define_static_array(
                      std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged())))
    {
        if constexpr (!std::meta::is_bit_field(one) &&
                      !std::meta::is_reference_type(std::meta::type_of(one))) {
            if constexpr (std::same_as<decltype(&[:one:]), P>)
                found = found || pointer == &[:one:];
        }
    }
    return found;
}

template <class T, class... Ps>
consteval bool every_pointer_is_the_address_of_a_public_member(const std::tuple<Ps...> &pointers)
{
    return std::apply([](const auto &...one) { return (is_the_address_of_a_public_member<T>(one) && ...); },
                      pointers);
}

#endif

// The checks that hold for every description, with a list of members and with none.
template <has_a_description T> struct checked_description_of {
    static constexpr tag_of_the_type tag = tag_of_the_description<T>();
    static_assert(
        !(
            requires { cbor::describe_members<T>::pointers; } &&
            requires { cbor::describe_members<T>::elements; }),
        "cbor: a cbor::describe_members lists its members as pointers of a map or as elements of an array, "
        "not both");
    static_assert(
        lists_its_members<T> == requires { cbor::describe_members<T>::names; },
        "cbor: a cbor::describe_members has its pointers or elements and its names together, or neither");
    static_assert(lists_its_members<T> || std::is_aggregate_v<T>,
                  "cbor: a class that is no aggregate lists its members in its cbor::describe_members");
    static constexpr bool holds = true;
};

template <lists_its_members T>
consteval bool has_one_tag_of_an_entry_for_each_pointer(std::size_t count) noexcept
{
    if constexpr (requires { cbor::describe_members<T>::tags; })
        return count == std::size(cbor::describe_members<T>::tags);
    else
        return true;
}

template <lists_its_members T> consteval const auto &pointers_of_the_description() noexcept
{
    if constexpr (lists_its_elements<T>)
        return cbor::describe_members<T>::elements;
    else
        return cbor::describe_members<T>::pointers;
}

template <lists_its_members T> struct description_of {
    static constexpr const auto &pointers = pointers_of_the_description<T>();
    static constexpr const auto &names = cbor::describe_members<T>::names;
    static constexpr std::size_t count = std::tuple_size_v<std::remove_cvref_t<decltype(pointers)>>;
    static_assert(count == std::size(names), "cbor: a cbor::describe_members has one name for each pointer");
    static_assert(has_one_tag_of_an_entry_for_each_pointer<T>(count),
                  "cbor: a cbor::describe_members has one tag of an entry for each pointer");
    static_assert(
        every_pointer_is_a_data_member_of_the_class_itself<T>(pointers),
        "cbor: a cbor::describe_members names a non-static data member of the class itself: no member "
        "of a base class, no static member and no member function");
    static_assert(no_described_member_is_const(pointers),
                  "cbor: a cbor::describe_members names no const member: decode fills each member");
    static_assert(each_pointer_stands_once(pointers, std::make_index_sequence<count>{}) &&
                      each_name_stands_once(names),
                  "cbor: a cbor::describe_members names each member once");
#if defined(__cpp_impl_reflection)
    static_assert(
        every_pointer_is_the_address_of_a_public_member<T>(pointers),
        "cbor: a cbor::describe_members names a public member of the class itself, and no member of an "
        "anonymous union");
#endif
};

template <std::size_t I, class T>
using type_of_described_member = typename class_and_type_of_a_member<
    std::tuple_element_t<I, std::remove_cvref_t<decltype(description_of<T>::pointers)>>>::type;

#if defined(__cpp_impl_reflection)

template <class T> consteval std::vector<std::meta::info> list_the_public_members()
{
    static_assert(std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty(),
                  "cbor: a struct with a base class is not read");
    return std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged());
}

template <class T>
inline constexpr auto public_members_of = std::define_static_array(list_the_public_members<T>());

template <class T> constexpr std::size_t count_the_members() noexcept
{
    if constexpr (has_a_description<T>)
        static_assert(checked_description_of<T>::holds);
    if constexpr (lists_its_members<T>)
        return description_of<T>::count;
    else
        return public_members_of<T>.size();
}

template <class T> inline constexpr std::size_t count_of_members = count_the_members<T>();

template <std::size_t I, class T> struct member_type {
    using type = typename[:std::meta::type_of(public_members_of<T>[I]):];
};
template <std::size_t I, lists_its_members T> struct member_type<I, T> {
    using type = type_of_described_member<I, T>;
};

#else

template <class T> constexpr std::size_t count_the_members() noexcept
{
    if constexpr (has_a_description<T>)
        static_assert(checked_description_of<T>::holds);
    if constexpr (lists_its_members<T>)
        return description_of<T>::count;
    else
        return boost::pfr::tuple_size_v<T>;
}

template <class T> inline constexpr std::size_t count_of_members = count_the_members<T>();

template <std::size_t I, class T> struct member_type : boost::pfr::tuple_element<I, T> {};
template <std::size_t I, lists_its_members T> struct member_type<I, T> {
    using type = type_of_described_member<I, T>;
};

#endif

template <class First, class Second>
inline constexpr std::size_t count_of_members<std::pair<First, Second>> = 2;
template <class... Ts> inline constexpr std::size_t count_of_members<std::tuple<Ts...>> = sizeof...(Ts);

template <std::size_t I, class First, class Second>
struct member_type<I, std::pair<First, Second>> : std::tuple_element<I, std::pair<First, Second>> {};
template <std::size_t I, class... Ts>
struct member_type<I, std::tuple<Ts...>> : std::tuple_element<I, std::tuple<Ts...>> {};
template <std::size_t I, class T> using type_of_member = typename member_type<I, T>::type;

// The tag that the entry (member, tag) gives member I, or none where the member stands with no entry.
template <class T, std::size_t I> consteval std::optional<tag_of_the_type> tag_of_the_entry() noexcept
{
    if constexpr (lists_its_members<T> && requires { cbor::describe_members<T>::tags; })
        return std::get<I>(cbor::describe_members<T>::tags);
    else
        return std::nullopt;
}

template <class T, std::size_t... I>
consteval bool a_member_has_a_tag_of_its_entry(std::index_sequence<I...>) noexcept
{
    return (tag_of_the_entry<T, I>().has_value() || ...);
}

template <std::size_t I, class T> constexpr auto &member(T &value) noexcept
{
    if constexpr (is_a_pair_or_a_tuple<std::remove_const_t<T>>)
        return std::get<I>(value);
    else if constexpr (lists_its_members<std::remove_const_t<T>>)
        return value.*std::get<I>(description_of<std::remove_const_t<T>>::pointers);
    else
#if defined(__cpp_impl_reflection)
        return value.[:public_members_of<std::remove_const_t<T>>[I]:];
#else
        return boost::pfr::get<I>(value);
#endif
}

#if defined(__cpp_impl_reflection)

template <class T, std::size_t... I>
constexpr std::array<std::string_view, sizeof...(I)>
names_of_the_members_at(std::index_sequence<I...>) noexcept
{
    return {
        std::string_view{std::define_static_string(std::meta::identifier_of(public_members_of<T>[I]))}...};
}

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    if constexpr (lists_its_members<T>) {
        std::array<std::string_view, count_of_members<T>> names{};
        std::ranges::copy(description_of<T>::names, names.begin());
        return names;
    } else
        return names_of_the_members_at<T>(std::make_index_sequence<count_of_members<T>>{});
}

#else

template <class T> constexpr std::array<std::string_view, count_of_members<T>> names_of_members() noexcept
{
    if constexpr (lists_its_members<T>) {
        std::array<std::string_view, count_of_members<T>> names{};
        std::ranges::copy(description_of<T>::names, names.begin());
        return names;
    } else
        return boost::pfr::names_as_array<T>();
}

#endif

// The tag of a struct: the one of its description, or no tag where it has none.
template <structure T> consteval tag_of_the_type tag_of_the_struct() noexcept
{
    if constexpr (has_a_description<T>) {
        static_assert(checked_description_of<T>::holds);
        return checked_description_of<T>::tag;
    } else {
        return {0, tag_requirement::not_a_tag};
    }
}

template <class T>
concept struct_that_names_a_tag =
    structure<T> && tag_of_the_struct<T>().requirement != tag_requirement::not_a_tag;

// The tag number of a struct where a tag must stand: cbor::schema reads every struct behind its tag.
template <structure T> constexpr std::uint64_t tag_number_of_the_struct() noexcept
{
    static_assert(has_a_description<T>,
                  "cbor: a struct or a class with no tag is not processed: name its tag number with "
                  "CBOR_DEFINE_TYPE(type, number) outside every namespace");
    static_assert(tag_of_the_struct<T>().requirement != tag_requirement::not_a_tag,
                  "cbor: cbor::schema takes no struct with cbor::untagged");
    return tag_of_the_struct<T>().number;
}

} // namespace cbor::detail

#endif
