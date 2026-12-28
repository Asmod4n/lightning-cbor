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
#include <span>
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

namespace detail
{
struct reader_of_an_owning;
}

/// A value together with the message that its views point into. A type that holds a view, such as a
/// `std::string_view`, is read into an `owning`, so the value and its message end together. Only a function
/// that `at_path` calls for each item takes a view without one, and that view is valid during the call only.
///
///     cbor::owning<lot> parked;
///     auto r = cbor::structs::decode(std::move(encoded), parked);
///     if (!r)
///         return r;
///     use(parked->name);
///     encoded = std::move(parked).base();
///
/// A decode moves the message in and copies none of its bytes; only a vector whose allocator is not equal to
/// the one of the `owning` is copied, as the standard library does it. `*` and `->` reach the value of a
/// named object only. A view that is copied out of the value ends with the `owning`. A move does not throw: a
/// `T` whose default construction or move throws ends the process there.
template <class T, class Bytes = std::vector<std::byte>> class owning
{
    Bytes bytes;
    T value{};
    friend struct detail::reader_of_an_owning;

    constexpr void empty_the_value()
    {
        if constexpr (std::movable<T>) {
            value = T{};
        } else {
            std::destroy_at(std::addressof(value));
            std::construct_at(std::addressof(value));
        }
    }

  public:
    constexpr owning() = default;
    owning(const owning &) = delete;
    owning &operator=(const owning &) = delete;
    constexpr ~owning() = default;
    constexpr owning(owning &&from) noexcept
        requires std::movable<T>
        : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})}
    {
    }
    constexpr owning &operator=(owning &&from) noexcept
        requires std::movable<T> &&
                 (std::allocator_traits<
                      typename Bytes::allocator_type>::propagate_on_container_move_assignment::value ||
                  std::allocator_traits<typename Bytes::allocator_type>::is_always_equal::value)
    {
        value = T{};
        bytes = std::move(from.bytes);
        value = std::exchange(from.value, T{});
        return *this;
    }
    constexpr const T &operator*() const & noexcept { return value; }
    void operator*() const && = delete;
    constexpr const T *operator->() const & noexcept { return std::addressof(value); }
    void operator->() const && = delete;
    /// Reaches a `cbor::schema::view`, which notes the first error of its reads and has no copy and no move.
    constexpr T &operator*() & noexcept
        requires(!std::movable<T>)
    {
        return value;
    }
    constexpr T *operator->() & noexcept
        requires(!std::movable<T>)
    {
        return std::addressof(value);
    }
    /// Gives the message back, as `std::ranges::owning_view::base` does. The value is `T{}` then.
    constexpr Bytes base() &&
    {
        empty_the_value();
        return std::move(bytes);
    }
};

namespace detail
{
struct reader_of_an_owning {
    template <byte B, class A, class T, class F>
    static constexpr decode_result read(std::vector<B, A> &&encoded,
                                        owning<T, std::vector<B, A>> &destination, F read_the_value)
    {
        destination.empty_the_value();
        destination.bytes = std::move(encoded);
        return read_the_value(std::span<const B>{destination.bytes}, destination.value);
    }
};
} // namespace detail

} // namespace cbor

#endif
