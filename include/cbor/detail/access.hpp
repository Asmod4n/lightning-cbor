// The element, the alternative or the block of a range at an index.
#ifndef CBOR_DETAIL_ACCESS_HPP
#define CBOR_DETAIL_ACCESS_HPP

#include "macros.hpp"

#include <cstddef>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace cbor::detail
{

template <std::ranges::contiguous_range R> constexpr auto &element_at(R &elements, std::size_t index) noexcept
{
    return std::span{elements}.subspan(index).front();
}

template <class R = void, std::size_t... I, class F, class... A>
constexpr R call_at_the_index(std::size_t index, std::index_sequence<I...>, const F &function, A... arguments)
{
    if constexpr (std::is_void_v<R>) {
        std::ignore = ((index == I ? (function(std::in_place_index<I>, arguments...), true) : false) || ...);
    } else {
        R result{};
        std::ignore =
            ((index == I ? (result = function(std::in_place_index<I>, arguments...), true) : false) || ...);
        return result;
    }
}

template <std::size_t I, class... Ts> constexpr auto &alternative_to_fill(std::variant<Ts...> &value)
{
    auto *const held = std::get_if<I>(&value);
    return held != nullptr ? *held : value.template emplace<I>();
}

template <std::size_t Size, std::ranges::viewable_range R> constexpr auto chunk(R &&whole)
{
    using difference = std::ranges::range_difference_t<R>;
    static_assert(Size > 0 && std::in_range<difference>(Size));
    auto all = std::views::all(std::forward<R>(whole));
    return std::views::iota(std::size_t{0}, std::ranges::size(std::views::stride(all, difference{Size}))) |
           std::views::transform(
               [all](std::size_t i) { return all | std::views::drop(i * Size) | std::views::take(Size); });
}

template <std::size_t Size, class R, class B, class F>
constexpr bool every_element_passes_with_its_bytes(R &&elements, std::span<B> bytes, F passes)
{
    if (std::ranges::size(elements) > bytes.size() / Size) [[unlikely]]
        return false;
    for (auto &element : elements) {
        if (!passes(element, bytes.template first<Size>())) [[unlikely]]
            return false;
        bytes = bytes.subspan(Size);
    }
    return true;
}

} // namespace cbor::detail

#endif
