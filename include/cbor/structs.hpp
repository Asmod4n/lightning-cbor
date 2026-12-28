// cbor::structs: a CBOR data item becomes a C++ value, and a C++ value becomes a CBOR data item (RFC 8949).
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_STRUCTS_HPP
#define CBOR_STRUCTS_HPP

#include "core.hpp"
#include "detail/variant.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace cbor
{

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

namespace detail
{
template <byte B, data_item T>
CBOR_COLD constexpr decode_result decode_behind_the_tags_of_self_described_cbor(std::span<const B> bytes,
                                                                                T &value)
{
    std::size_t passed = 0;
    while (const cursor<B> behind =
               read_the_tag_number(start_at(bytes.subspan(passed)), tag_of_self_described_cbor))
        passed = place_in(bytes, behind);
    const std::span<const B> item = bytes.subspan(passed);
    empty_and_keep_the_allocator(value);
    if (passed != 0) {
        const cursor<B> end = read(start_at(item), value);
        if (end)
            return {place_in(bytes, end), errc{}};
        empty_and_keep_the_allocator(value);
    }
    const decode_result of_the_item = find_the_error_and_change(value, item);
    empty_and_keep_the_allocator(value);
    return {passed + of_the_item.offset, of_the_item.ec};
}

template <byte B, data_item T> constexpr decode_result decode_from(std::span<const B> bytes, T &value)
{
    const cursor<B> end = read(start_at(bytes), value);
    if (!end) [[unlikely]]
        return decode_behind_the_tags_of_self_described_cbor(bytes, value);
    return {place_in(bytes, end), errc{}};
}

template <byte B, class A, data_item T>
constexpr decode_result decode_into_owning(std::vector<B, A> &&encoded,
                                           owning<T, std::vector<B, A>> &destination)
{
    destination.value = T{};
    destination.bytes = std::move(encoded);
    const std::span<const B> bytes{destination.bytes};
    return decode_from(bytes, destination.value);
}

} // namespace detail

namespace structs
{

/// Reads the first data item of `encoded` into `value`. After an error, `value` holds `T{}`.
/// A `std::string` and a `std::vector<std::byte>` get a copy of the bytes. Every `decode` of `cbor::structs`
/// passes tag 55799 of self-described CBOR (RFC 8949, section 3.4.6) at the start of `encoded` and reads the
/// item behind it. An enumeration is read as its underlying type, and every value of that type is taken: the
/// value need not be an enumerator. A `std::chrono::sys_seconds` is tag 1 with an integer, or with a
/// floating-point number that has no fraction, or the extended time of RFC 9581 (tag 1001) with no fraction;
/// a `std::chrono::year_month_day` is tag 100 with the days since 1970-01-01. A `std::chrono::sys_time` of
/// milliseconds, microseconds or nanoseconds is the extended time of RFC 9581 (tag 1001), and a
/// `std::chrono::seconds`, `milliseconds`, `microseconds` or `nanoseconds` is its duration (tag 1002): key 1
/// holds the whole seconds and one of the keys -3 to -18 the fraction; a fraction finer than the type, a
/// timescale that is not UTC, and an unsigned key other than 1 and 13 are errors, and every other negative
/// key and every text key is passed. A `std::variant` takes the alternative that the head of the item
/// selects: its major type, and for a tagged alternative its tag number. An unsigned integer goes to an
/// alternative that holds no negative number before one that does. A variant in which two alternatives take
/// the same head does not compile. A `float` and a `double` also take an integer that they hold exactly, and
/// each other integer is `errc::result_out_of_range`; in a variant they take it where no alternative has an
/// integer type. A count in `encoded` reserves memory only for as many elements as the
/// bytes left can hold at the least size of an element on the wire; so a container of elements that are large
/// in memory and small on the wire, such as a `std::vector` of `std::optional` of a large struct read from
/// nulls, takes that factor more memory than `encoded` has bytes. A `std::unordered_map` and a
/// `std::unordered_set` hash the keys of the peer with their own hash: for input from outside, give them a
/// keyed hash. A container keeps its allocator, also after an error, and gives it to its elements as the
/// standard library does. So a `std::pmr` container takes memory only from its resource, and a resource that
/// is full throws `std::bad_alloc`. The standard library gives no allocator to the member of a struct, to a
/// `std::optional` or to a `std::variant`: a container that `decode` makes inside of one takes its memory
/// from `std::pmr::get_default_resource()`.
template <range_of_bytes R, detail::data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &&encoded, T &value) = delete;

/// Reads the first data item of `encoded` into `value`, which then points into `encoded`. A temporary that
/// owns its bytes does not compile as `encoded`: the view would outlive it.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of the bytes that the view `encoded` points at into `value`, which then points
/// at the same bytes.
template <range_of_bytes R, detail::data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Moves `encoded` into `value` and reads its first data item there. The views of the value point into bytes
/// that the value owns.
template <byte B, class A, detail::data_item T>
constexpr const decode_result decode(std::vector<B, A> &&encoded, owning<T, std::vector<B, A>> &value)
{
    return detail::decode_into_owning(std::move(encoded), value);
}

/// Writes `value` to the start of `destination` as one data item in the preferred serialization of RFC 8949,
/// section 4.1: an integer, a length and a floating-point number in the shortest form that keeps the value.
/// So the size of the item depends on the value; a number takes at most the bytes of its type and one more.
/// It throws `std::invalid_argument` for a `std::u8string` whose content is not UTF-8, for a `char8_t`,
/// `char16_t` or `char32_t` that is no single character, for a `std::chrono::year_month_day` that is no date
/// of the calendar and for a `std::variant` that holds no value. `destination` is a contiguous range of bytes
/// of a fixed size that outlives the call, such as a `std::array`, a C array or a `std::span`.
template <detail::output_range_of_bytes R, detail::data_item T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    detail::append(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item in the preferred serialization of RFC 8949, section 4.1:
/// an integer, a length and a floating-point number in the shortest form that keeps the value. So the size of
/// the item depends on the value. It throws `std::invalid_argument` for a
/// `std::u8string` whose content is not UTF-8, for a `char8_t`, `char16_t` or `char32_t` that is no single
/// character, for a `std::chrono::year_month_day` that is no date of the
/// calendar and for a `std::variant` that holds no value. After any exception, also one of the allocator,
/// `destination` holds what it held before. It returns the size of `destination` after the item.
template <byte B, class A, detail::data_item T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
    detail::blocked_sink<B, A> sink{destination};
    detail::append(sink, value);
    sink.flush();
    detail::throw_for_a_wrong_value_in(sink);
    guard.is_kept = true;
    return {destination.size(), errc{}};
}

} // namespace structs

namespace detail
{

template <const auto &value>
inline constexpr std::size_t size_of_the_encoded_item_of = [] {
    std::vector<std::byte> bytes;
    structs::encode(bytes, value);
    return bytes.size();
}();

template <const auto &value>
inline constexpr std::array<std::byte, size_of_the_encoded_item_of<value>> encoded_item_of = [] {
    std::vector<std::byte> bytes;
    structs::encode(bytes, value);
    std::array<std::byte, size_of_the_encoded_item_of<value>> item{};
    std::ranges::copy(bytes, item.begin());
    return item;
}();

} // namespace detail

namespace structs
{

/// Gives the data item of `value` as the compiler made it: a `std::array` of exactly its bytes. They are the
/// bytes that `encode` writes into a destination for `value`: the preferred serialization of RFC 8949,
/// section 4.1, with the keys of each struct in the order of section 4.2.1, so every CBOR decoder reads them.
/// `value` names an object that is usable in constant expressions and has static storage duration: a
/// `constexpr` variable at namespace scope, a `static constexpr` variable of a function, or a member or an
/// element of one. In a header such a variable is `inline constexpr`, so that every translation unit names
/// the same object. A value that `encode` refuses with an exception, such as a `std::chrono::year_month_day`
/// that is no date of the calendar, does not compile. The compiler evaluates the item within its limit of
/// steps for a constant expression, which a value of several kilobytes can pass.
template <const auto &value>
    requires detail::data_item<std::remove_cvref_t<decltype(value)>>
constexpr const std::array<std::byte, detail::size_of_the_encoded_item_of<value>> &encode() noexcept
{
    return detail::encoded_item_of<value>;
}

} // namespace structs
} // namespace cbor

#endif
