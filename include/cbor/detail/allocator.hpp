// How a container gives its allocator to what a read makes inside of it.
#ifndef CBOR_DETAIL_ALLOCATOR_HPP
#define CBOR_DETAIL_ALLOCATOR_HPP

#include "concepts.hpp"
#include "members.hpp"
#include "views.hpp"

#include <cstddef>
#include <memory>
#include <memory_resource>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <class A> inline constexpr bool has_a_state = !std::allocator_traits<A>::is_always_equal::value;

template <class T>
concept container_with_a_state_in_its_allocator =
    requires { requires has_a_state<typename T::allocator_type>; } ||
    requires { requires has_a_state<typename T::container_type::allocator_type>; } ||
    requires { requires has_a_state<typename T::key_container_type::allocator_type>; } ||
    requires { requires has_a_state<typename T::mapped_container_type::allocator_type>; };

template <class T>
concept container_that_shows_its_allocator =
    container_with_a_state_in_its_allocator<T> &&
    (requires(const T &container) { container.get_allocator(); } ||
     requires(const T &container) {
         container.keys().get_allocator();
         requires has_a_state<typename T::key_container_type::allocator_type>;
         requires has_a_state<typename T::mapped_container_type::allocator_type>;
     });

template <container_that_shows_its_allocator T> constexpr auto allocator_of(const T &container) noexcept
{
    if constexpr (requires { container.get_allocator(); })
        return container.get_allocator();
    else
        return container.keys().get_allocator();
}

template <class A> inline constexpr bool is_a_polymorphic_allocator = false;
template <class E>
inline constexpr bool is_a_polymorphic_allocator<std::pmr::polymorphic_allocator<E>> = true;

template <class T, class A>
inline constexpr bool keeps_the_allocator_that_makes_it =
    is_a_polymorphic_allocator<A> && std::uses_allocator_v<T, A> && !is_a_pair_or_a_tuple<T>;

template <class T, class Question> consteval bool holds_for_a_part_of(Question question)
{
    if constexpr (is_an_optional<T>) {
        return question(std::type_identity<typename T::value_type>{});
    } else if constexpr (is_a_tagged_item<T>) {
        return question(std::type_identity<decltype(T::content)>{});
    } else if constexpr (is_a_variant<T>) {
        return [&]<class... Ts>(std::type_identity<std::variant<Ts...>>) {
            return (question(std::type_identity<Ts>{}) || ...);
        }(std::type_identity<T>{});
    } else if constexpr (is_a_std_array<T>) {
        return question(std::type_identity<typename T::value_type>{});
    } else if constexpr (is_a_pair_or_a_tuple<T> || structure<T>) {
        if constexpr (holds_itself<T>::value)
            return false;
        else
            return [&]<std::size_t... I>(std::index_sequence<I...>) {
                return (question(std::type_identity<type_of_member<I, T>>{}) || ...);
            }(std::make_index_sequence<count_of_members<T>>{});
    } else {
        return false;
    }
}

template <class T, class Question> consteval bool holds_for_an_element_of(Question question)
{
    if constexpr (!std::ranges::range<T> || std::ranges::view<T> || is_a_std_array<T>)
        return false;
    else if constexpr (map<T>)
        return question(std::type_identity<typename T::key_type>{}) ||
               question(std::type_identity<typename T::mapped_type>{});
    else
        return question(std::type_identity<std::ranges::range_value_t<T>>{});
}

template <class T> consteval bool takes_an_allocator()
{
    if constexpr (container_with_a_state_in_its_allocator<T>) {
        return true;
    } else {
        const auto of_one = []<class E>(std::type_identity<E>) { return takes_an_allocator<E>(); };
        return holds_for_a_part_of<T>(of_one) || holds_for_an_element_of<T>(of_one);
    }
}

template <class T> consteval bool misses_an_allocator();
template <class T, class A> consteval bool misses_an_allocator_from();

template <class T> consteval bool an_element_misses_an_allocator()
{
    if constexpr (container_that_shows_its_allocator<T>) {
        using A = decltype(allocator_of(std::declval<const T &>()));
        return holds_for_an_element_of<T>([]<class E>(std::type_identity<E>) {
            if constexpr (keeps_the_allocator_that_makes_it<E, A>)
                return misses_an_allocator<E>();
            else
                return misses_an_allocator_from<E, A>();
        });
    } else {
        return holds_for_an_element_of<T>(
            []<class E>(std::type_identity<E>) { return takes_an_allocator<E>(); });
    }
}

template <class T> consteval bool misses_an_allocator()
{
    if constexpr (is_an_optional<T> || is_a_variant<T>)
        return takes_an_allocator<T>();
    else
        return an_element_misses_an_allocator<T>() ||
               holds_for_a_part_of<T>([]<class M>(std::type_identity<M>) {
                   if constexpr (container_with_a_state_in_its_allocator<M>)
                       return !std::is_nothrow_default_constructible_v<M> || misses_an_allocator<M>();
                   else
                       return misses_an_allocator<M>();
               });
}

template <class T, class A> consteval bool misses_an_allocator_from()
{
    if constexpr (is_a_variant<T>)
        return takes_an_allocator<T>();
    else if constexpr (container_with_a_state_in_its_allocator<T>)
        return !container_that_shows_its_allocator<T> || !std::uses_allocator_v<T, A> ||
               !std::is_nothrow_default_constructible_v<T> || !std::is_nothrow_move_constructible_v<T> ||
               an_element_misses_an_allocator<T>();
    else
        return an_element_misses_an_allocator<T>() ||
               (takes_an_allocator<T>() && !std::is_nothrow_move_constructible_v<T>) ||
               holds_for_a_part_of<T>(
                   []<class M>(std::type_identity<M>) { return misses_an_allocator_from<M, A>(); });
}

template <class T> constexpr void every_container_gets_an_allocator() noexcept
{
    static_assert(!misses_an_allocator<T>(),
                  "cbor: a container with an allocator of its own, such as a std::pmr::string, stands where "
                  "no container gives it that allocator, so it would take memory past the limit of the "
                  "program: inside a std::variant, in a std::optional with no std::pmr container around it, "
                  "or as an element of a container with std::allocator. A struct that holds such a container "
                  "holds no std::deque and no other type that takes memory when it is made or moved");
}

template <class T, class A> constexpr void replace_the_allocator(T &value, const A &allocator)
{
    if constexpr (!takes_an_allocator<T>()) {
        return;
    } else if constexpr (container_that_shows_its_allocator<T>) {
        const decltype(allocator_of(value)) wanted{allocator};
        if (allocator_of(value) == wanted)
            return;
        T empty = std::make_obj_using_allocator<T>(allocator);
        std::destroy_at(std::addressof(value));
        std::construct_at(std::addressof(value), std::move(empty));
    } else if constexpr (is_an_optional<T>) {
        replace_the_allocator(value.has_value() ? *value : value.emplace(), allocator);
    } else if constexpr (is_a_tagged_item<T>) {
        replace_the_allocator(value.content, allocator);
    } else if constexpr (is_a_std_array<T>) {
        for (auto &element : value)
            replace_the_allocator(element, allocator);
    } else if constexpr (is_a_pair_or_a_tuple<T> || structure<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (replace_the_allocator(member<I>(value), allocator), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T> constexpr void replace_the_allocators_by_those_of(T &value, const T &other)
{
    if constexpr (container_that_shows_its_allocator<T>) {
        replace_the_allocator(value, allocator_of(other));
    } else if constexpr (is_a_tagged_item<T>) {
        replace_the_allocators_by_those_of(value.content, other.content);
    } else if constexpr (is_a_std_array<T> && takes_an_allocator<T>()) {
        auto of_the_other = other.begin();
        for (auto &element : value)
            replace_the_allocators_by_those_of(element, *of_the_other++);
    } else if constexpr ((is_a_pair_or_a_tuple<T> || structure<T>) && takes_an_allocator<T>()) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (replace_the_allocators_by_those_of(member<I>(value), member<I>(other)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T> constexpr void empty_and_keep_the_allocator(T &value)
{
    if constexpr (container_with_a_state_in_its_allocator<T>) {
        value.clear();
    } else if constexpr (takes_an_allocator<T>()) {
        T empty{};
        replace_the_allocators_by_those_of(empty, value);
        value = std::move(empty);
    } else {
        value = T{};
    }
}

template <class T>
concept container_that_empties_itself = std::ranges::range<T> && requires(T &value) {
    value.clear();
    value.empty();
};

template <class T> constexpr void move_the_storage(T &to, T &from)
{
    if constexpr (container_that_empties_itself<T>) {
        if (to.empty()) {
            from.clear();
            to = std::move(from);
        }
    } else if constexpr (is_a_tagged_item<T>) {
        move_the_storage(to.content, from.content);
    } else if constexpr (is_a_std_array<T>) {
        auto of_the_other = from.begin();
        for (auto &element : to)
            move_the_storage(element, *of_the_other++);
    } else if constexpr (is_a_pair_or_a_tuple<T> || structure<T>) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (move_the_storage(member<I>(to), member<I>(from)), ...);
        }(std::make_index_sequence<count_of_members<T>>{});
    }
}

template <class T> constexpr void empty_and_keep_the_storage(T &value)
{
    if constexpr (container_that_empties_itself<T>) {
        value.clear();
    } else if constexpr (std::is_trivially_destructible_v<T> || takes_an_allocator<T>()) {
        empty_and_keep_the_allocator(value);
    } else {
        T empty{};
        move_the_storage(empty, value);
        value = std::move(empty);
    }
}

template <class Container, class E>
constexpr void give_the_allocator_to_the_element(const Container &container, E &element)
{
    if constexpr (container_that_shows_its_allocator<Container> && takes_an_allocator<E>()) {
        if constexpr (!keeps_the_allocator_that_makes_it<E, decltype(allocator_of(container))>)
            replace_the_allocator(element, allocator_of(container));
    }
}

template <class V, class Container> constexpr V value_with_the_allocator_of(const Container &container)
{
    if constexpr (container_that_shows_its_allocator<Container> && takes_an_allocator<V>()) {
        V value = std::make_obj_using_allocator<V>(allocator_of(container));
        give_the_allocator_to_the_element(container, value);
        return value;
    } else {
        return V{};
    }
}

template <class T> constexpr T &value_to_fill(std::optional<T> &value)
{
    if constexpr (takes_an_allocator<T>())
        return value.has_value() ? *value : value.emplace();
    else
        return value.emplace();
}

} // namespace cbor::detail

#endif
