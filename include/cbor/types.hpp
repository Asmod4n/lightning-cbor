// The types of cbor for a data item that C++ and its standard library have no type for: a tagged data item, a
// simple value, undefined and a bignum (RFC 8949, sections 3.3 and 3.4), and a value that owns its bytes.
// https://www.rfc-editor.org/rfc/rfc8949#section-3.4
#ifndef CBOR_TYPES_HPP
#define CBOR_TYPES_HPP

#include "detail/concepts.hpp"
#include "error.hpp"

#include <concepts>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace cbor
{

/// The type that `cbor::tagged_item<T, Tag>` names, with its tag in one form.
template <class T, detail::tag_of_the_type Tag>
    requires(Tag.requirement != detail::tag_requirement::not_a_tag &&
             detail::is_a_tag_for_the_user(Tag.number))
struct basic_tagged_item {
    static_assert(!detail::structure<T>,
                  "cbor: a struct names its own tag, and a cbor::tagged_item holds no struct");
    T content;
    template <std::same_as<T> U> constexpr bool operator==(const basic_tagged_item<U, Tag> &other) const
    {
        return content == other.content;
    }
};

template <class T, class Bytes = std::vector<std::byte>> class owning;

namespace detail
{
template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded,
                                           owning<T, std::vector<B, A>> &destination);
}

/// A value together with the bytes that its views point into. The bytes live as long as the value.
/// `*` and `->` reach the value of a named object only.
template <class T, class Bytes> class owning
{
    Bytes bytes;
    T value{};
    template <byte B, class A, detail::data_item U>
    friend constexpr decode_result detail::decode_into_owning(std::vector<B, A> &&encoded,
                                                              owning<U, std::vector<B, A>> &destination);

  public:
    constexpr owning() = default;
    owning(const owning &) = delete;
    owning &operator=(const owning &) = delete;
    constexpr ~owning() = default;
    constexpr owning(owning &&from) noexcept
        : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})}
    {
    }
    constexpr owning &operator=(owning &&from) noexcept
        requires std::allocator_traits<
                     typename Bytes::allocator_type>::propagate_on_container_move_assignment::value
                 || std::allocator_traits<typename Bytes::allocator_type>::is_always_equal::value
    {
        value = T{};
        bytes = std::move(from.bytes);
        value = std::exchange(from.value, T{});
        return *this;
    }
    constexpr const T &operator*() const & noexcept { return value; }
    void operator*() const && = delete;
    constexpr const T *operator->() const & noexcept { return &value; }
    void operator->() const && = delete;
};

} // namespace cbor

#endif
