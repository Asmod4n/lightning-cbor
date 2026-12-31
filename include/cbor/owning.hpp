// cbor::owning: a value together with the message that its views point into, as std::ranges::owning_view
// holds the range that it is a view of. https://eel.is/c++draft/range.owning.view
#ifndef CBOR_OWNING_HPP
#define CBOR_OWNING_HPP

#include "detail/bytes.hpp"
#include "detail/concepts.hpp"
#include "detail/macros.hpp"
#include "error.hpp"

#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor
{

namespace detail
{
template <class T>
concept vector_of_bytes = is_a_vector<T> && byte<typename T::value_type>;

struct reader_of_an_owning;
} // namespace detail

/// A message and the value that is read from it, in one object. `T` is the type of the value: a struct, a
/// `std::string_view`, a `std::vector` of views, a `cbor::data_item`, or any other type that a `decode`
/// fills. The views in the value point into the message of the same object, so the two live and end together.
///
///     cbor::owning<person> p{std::move(buffer)};
///     const auto r = cbor::structs::decode(p);
///     if (r)
///         use(p->name);
///
/// One object takes one message after the other with `replace` or `assign`; the value and the buffer keep
/// their memory for the next message. After a `replace`, an `assign` or an `extract`, the value is read again
/// only after the next `decode`: until then its views point to the message before, and the library does not
/// check that. The same holds for a view that the program copied out of the value. A program that needs a
/// text for longer copies it into a `std::string`. `Bytes` is a `std::vector`, because a move of a short
/// `std::string` moves its bytes to another place; `assign` takes the bytes of a `std::string`.
template <class T, class Bytes = std::vector<std::byte>>
    requires detail::vector_of_bytes<Bytes> && std::default_initializable<T> && std::movable<T>
class owning
{
    Bytes bytes;
    T value{};
    friend struct detail::reader_of_an_owning;

  public:
    constexpr owning() = default;
    /// Takes the memory of `encoded` and copies no byte. The value is `T{}` until a `decode`.
    constexpr explicit owning(Bytes encoded) : bytes{std::move(encoded)} {}
    /// The same with a value whose containers give their allocators to what a `decode` makes: a value of a
    /// `std::pmr` container limits the memory, as `cbor::structs::decode` says.
    constexpr owning(Bytes encoded, T value_to_fill)
        : bytes{std::move(encoded)}, value{std::move(value_to_fill)}
    {
    }
    owning(const owning &) = CBOR_DELETED("cbor: a copy of the views would point into the first message");
    owning &
    operator=(const owning &) = CBOR_DELETED("cbor: a copy of the views would point into the first message");
    /// The views stay valid in the object that is made, and `from` holds no message and `T{}`. It is there
    /// only for a `T` whose move throws nothing; where the default construction of `T` throws, the process
    /// ends.
    constexpr owning(owning &&from) noexcept
        requires std::is_nothrow_move_constructible_v<T>
        : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})}
    {
    }
    /// The same for an object that exists. It is there only where the allocator of `Bytes` moves the memory
    /// and copies no byte.
    constexpr owning &operator=(owning &&from) noexcept
        requires std::is_nothrow_move_assignable_v<Bytes> && std::is_nothrow_move_assignable_v<T>
    {
        if (this == std::addressof(from))
            return *this;
        bytes = std::exchange(from.bytes, Bytes(from.bytes.get_allocator()));
        value = std::exchange(from.value, T{});
        return *this;
    }
    constexpr ~owning() = default;

    /// The value that the last `decode` filled, for reading only.
    [[nodiscard]] constexpr const T &operator*() const & noexcept CBOR_LIFETIMEBOUND { return value; }
    [[nodiscard]] constexpr const T *operator->() const & noexcept CBOR_LIFETIMEBOUND
    {
        return std::addressof(value);
    }
    /// Does not compile: a temporary object ends before the view into its message is used.
    void operator*() const && = CBOR_DELETED("cbor: give the cbor::owning a name");
    void operator->() const && = CBOR_DELETED("cbor: give the cbor::owning a name");

    /// Takes `encoded` as the next message. No byte is copied; only a vector whose allocator is not equal to
    /// the one of this object is copied, as the standard library does it, and that can throw
    /// `std::bad_alloc`. The program catches it, or the process ends.
    constexpr void replace(Bytes encoded) { bytes = std::move(encoded); }
    /// Copies the bytes of `encoded` into the buffer of this object as the next message. The buffer takes
    /// more memory only where it is too small, and it throws `std::bad_alloc` where there is none: the
    /// program catches it, or the process ends. `encoded` is no part of the message of this object, as
    /// `std::vector::assign` asks.
    template <range_of_bytes R> constexpr void assign(const R &encoded)
    {
        const auto given = detail::view_as<typename Bytes::value_type>(detail::bytes_of(encoded));
        bytes.assign(given.begin(), given.end());
    }
    /// Gives the message back with its memory. This object then holds no message.
    [[nodiscard]] constexpr Bytes extract() noexcept
    {
        return std::exchange(bytes, Bytes(bytes.get_allocator()));
    }
};

namespace detail
{
struct reader_of_an_owning {
    template <class T, class Bytes, class Read>
    static constexpr decode_result read(owning<T, Bytes> &both, Read read_the_value)
    {
        return read_the_value(bytes_of(std::as_const(both.bytes)), both.value);
    }
    template <class T, class Bytes, class Change>
    static constexpr decode_result change(owning<T, Bytes> &both, Change change_the_bytes_and_the_value)
    {
        return change_the_bytes_and_the_value(both.bytes, both.value);
    }
};
} // namespace detail

} // namespace cbor

#endif
