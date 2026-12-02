// cbor::structs: a CBOR data item becomes a C++ value, and a C++ value becomes a CBOR data item (RFC 8949).
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_STRUCTS_HPP
#define CBOR_STRUCTS_HPP

#include "core.hpp"

#include <vector>

namespace cbor
{

template <class T, class Bytes = std::vector<std::byte>> class owning;

namespace detail
{
template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded, owning<T, std::vector<B, A>> &destination);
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
    constexpr owning(owning &&from) noexcept
        : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})}
    {
    }
    constexpr owning &operator=(owning &&from) noexcept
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

namespace detail
{
template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded, owning<T, std::vector<B, A>> &destination)
{
    destination.value = T{};
    destination.bytes = std::move(encoded);
    const std::span<const B> bytes{destination.bytes};
    const detail::cursor<B> end = detail::read(detail::start_at(bytes), destination.value);
    if (!end) [[unlikely]] {
        destination.value = T{};
        return detail::find_the_error<T>(bytes);
    }
    return {bytes.size() - end.remaining(), errc{}};
}

template <byte B, data_item T> constexpr decode_result decode_from(std::span<const B> bytes, T &value)
{
    const cursor<B> end = read(start_at(bytes), value);
    if (!end) [[unlikely]] {
        value = T{};
        return find_the_error<T>(bytes);
    }
    return {bytes.size() - end.remaining(), errc{}};
}
}

namespace structs
{

/// Reads the first data item of `encoded` into `value`. After an error, `value` holds `T{}`.
/// A `std::string` and a `std::vector<std::byte>` get a copy of the bytes.
template <range_of_bytes R, detail::data_item T>
    requires(!detail::holds_a_view<T>)
constexpr decode_result decode(const R &encoded, T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of `encoded` into `value`, which then points into `encoded`. A temporary that
/// owns its bytes does not compile as `encoded`: the view would outlive it.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<R>)
constexpr decode_result decode(R &encoded CBOR_CAPTURED_BY(value), T &value) noexcept
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of the bytes that the view `encoded` points at into `value`, which then points
/// at the same bytes.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr decode_result decode(R encoded CBOR_CAPTURED_BY(value), T &value) noexcept
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Moves `encoded` into `value` and reads its first data item there. The views of the value point into bytes
/// that the value owns.
template <byte B, class A, detail::data_item T>
constexpr decode_result decode(std::vector<B, A> &&encoded, owning<T, std::vector<B, A>> &value)
{
    return detail::decode_into_owning(std::move(encoded), value);
}

/// Writes `value` to the start of `destination` as one data item. An integer and a floating-point number
/// are written in the width of their type.
template <byte B, std::size_t N, detail::scalar T>
constexpr encode_result encode(std::span<B, N> destination, T value) noexcept
{
    const auto item = detail::data_item_of(value);
    if (destination.size() < item.size()) [[unlikely]]
        return {0, errc::output_too_small};
    std::ranges::transform(item, destination.begin(), [](std::byte from) { return static_cast<B>(from); });
    return {item.size(), errc{}};
}

/// Appends `value` to `destination` as one data item. An integer and a floating-point number are written in
/// the width of their type.
template <byte B, class A, detail::scalar T> constexpr void encode(std::vector<B, A> &destination, T value)
{
    const auto item = detail::data_item_of(value);
    destination.append_range(item | std::views::transform([](std::byte from) { return static_cast<B>(from); }));
}

/// Writes a text string or a byte string to the start of `destination` as one data item.
template <byte B, std::size_t N, detail::string T>
constexpr encode_result encode(std::span<B, N> destination, const T &value) noexcept
{
    const detail::shortest_head head = detail::head_in_shortest_form(detail::major_type_of<T>, value.size());
    if (destination.size() < head.size || destination.size() - head.size < value.size()) [[unlikely]]
        return {0, errc::output_too_small};
    const auto after_the_head = std::ranges::transform(head.used(), destination.begin(), [](std::byte from) {
                                    return static_cast<B>(from);
                                }).out;
    std::ranges::transform(value, after_the_head, [](auto from) { return static_cast<B>(from); });
    return {head.size + value.size(), errc{}};
}

/// Appends a text string or a byte string to `destination` as one data item.
template <byte B, class A, detail::string T> constexpr void encode(std::vector<B, A> &destination, const T &value)
{
    const detail::shortest_head head = detail::head_in_shortest_form(detail::major_type_of<T>, value.size());
    destination.append_range(head.used() |
                             std::views::transform([](std::byte from) { return static_cast<B>(from); }));
    destination.append_range(value | std::views::transform([](auto from) { return static_cast<B>(from); }));
}

}
}

#endif
