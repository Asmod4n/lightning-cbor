// cbor::structs: a CBOR data item becomes a C++ value, and a C++ value becomes a CBOR data item (RFC 8949).
// https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_STRUCTS_HPP
#define CBOR_STRUCTS_HPP

#include "detail/variant.hpp"
#include "owning.hpp"
#include "types.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <span>
#include <type_traits>
#include <vector>

#if defined(WITH_GMP)
#include "gmp.hpp"
#endif

namespace cbor
{

namespace detail
{
template <byte B, stands_for_a_data_item T>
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
    return name_a_shared_value(bytes, {passed + of_the_item.offset, of_the_item.ec});
}

template <byte B, stands_for_a_data_item T>
constexpr decode_result decode_from(std::span<const B> bytes, T &value)
{
    every_container_gets_an_allocator<T>();
    const cursor<B> end = read(start_at(bytes), value);
    if (!end) [[unlikely]]
        return decode_behind_the_tags_of_self_described_cbor(bytes, value);
    return {place_in(bytes, end), errc{}};
}

} // namespace detail

namespace structs
{

/// Reads the first data item of `encoded` into `value`. After an error, `value` holds `T{}`.
/// A `std::string` and a `std::vector<std::byte>` get a copy of the bytes. Every `decode` of `cbor::structs`
/// passes tag 55799 of self-described CBOR (RFC 8949, section 3.4.6) at the start of `encoded` and reads the
/// item behind it; only a `cbor::data_item` keeps that tag. An enumeration is read as its underlying type,
/// and every value of that type is taken: the value need not be an enumerator. A type of `std::chrono` needs
/// `#include <cbor/chrono.hpp>`. A `std::chrono::sys_seconds` is tag 1 with an integer, or with a
/// floating-point number that has no fraction, or the extended time of RFC 9581 (tag 1001) with no fraction;
/// a `std::chrono::year_month_day` is tag 100 with the days since 1970-01-01, or tag 1004 with a text such as
/// "2026-12-17". A `std::chrono::sys_time` of milliseconds, microseconds or nanoseconds is the extended time
/// of RFC 9581 (tag 1001), or tag 1 with a number: a floating-point number gives the nearest time of the
/// type, and it is `errc::result_out_of_range` where it names a finer fraction than the type holds. A number
/// one place beside the nearest one, as `milliseconds * 0.001` gives it, still names the time. At the times
/// of today a `double` does not hold single nanoseconds. Each `std::chrono::sys_time` of these also
/// takes tag 0 with a text such as "2026-12-17T05:00:00.5Z", exact and with no floating-point number between;
/// for a text of another form the error is `errc::invalid_argument`. In a `std::variant` each time and date
/// takes only the tag that `encode` writes. A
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
/// keyed hash. A container keeps its allocator, also after an error, and gives it to everything that `decode`
/// makes inside of it, also to the member of a struct and to a `std::optional`. So a `std::pmr` container
/// takes memory only from its resource, and a `std::pmr::monotonic_buffer_resource` over a block of the
/// program, with `std::pmr::null_memory_resource()` behind it, is a hard limit. A `value` with a `std::pmr`
/// container that no container around it gives an allocator, such as one in a `std::variant`, does not
/// compile. A container with `std::allocator` has no limit. It throws `std::bad_alloc` where the allocator of
/// a container has no more memory, and `value` then holds a part of the message: the program catches it, or
/// the process ends. In a build with no exceptions the process ends. A `value` with no container in it takes
/// no memory and throws nothing. A `mpz_class` takes its memory from GMP, which ends the process where there
/// is none.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Does not compile: a view points into `encoded`, so `encoded` is const and has a name, or is a view itself.
template <detail::message_that_ends_or_changes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T>
void decode(R &&, T &) = CBOR_DELETED("cbor: a view needs a const message or a span");

/// Reads the first data item of `encoded` into `value`. A `std::string_view`, a `std::span` of bytes, a
/// `cbor::bignum` and a `cbor::data_item` in it get a pointer into `encoded` and a length, and no byte is
/// copied. They are valid as long as `encoded` lives. So `encoded` is an object that the program declared
/// const; for a buffer that the program fills again, it gives a `std::span<const std::byte>` and keeps the
/// bytes as they are itself. `encoded` is input only: it is never the destination of an `encode`, because a
/// vector moves its bytes when it grows, and each view into it then points to freed memory. A program that
/// needs both copies the vector first. After an exception, such as `std::bad_alloc`, `value` can still hold
/// views into an earlier message.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T> && detail::message_that_owns_its_bytes<R>
constexpr const decode_result decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of the bytes that the view `encoded` points at into `value`, which then points
/// at the same bytes.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_from(detail::bytes_of(encoded), value);
}

/// Reads the first data item of the message in `both` into the value in `both`: `cbor::owning<person>
/// p{std::move(buffer)}; cbor::structs::decode(p);`. The views in the value point into that message. After an
/// error the value is `T{}`, and the message stays in `both`. An exception, such as `std::bad_alloc`, goes to
/// the caller: the program catches it, or the process ends.
template <detail::stands_for_a_data_item T, class Bytes>
constexpr const decode_result decode(owning<T, Bytes> &both)
{
    return detail::reader_of_an_owning::read(
        both, [](const auto bytes, T &value) { return structs::decode(bytes, value); });
}

/// Writes `value` to the start of `destination` as one data item in the preferred serialization of RFC 8949,
/// section 4.1: an integer, a length and a floating-point number in the shortest form that keeps the value.
/// So the size of the item depends on the value; a number takes at most the bytes of its type and one more.
/// It throws `std::invalid_argument` for a `std::u8string` whose content is not UTF-8, for a `char8_t`,
/// `char16_t` or `char32_t` that is no single character, for a `std::chrono::year_month_day` that is no date
/// of the calendar, for a `std::variant` that holds no value and for a `cbor::data_item` that is empty or
/// whose bytes changed and are no longer one well-formed item. `destination` is a contiguous range of bytes
/// of a fixed size that outlives the call, such as a `std::array`, a C array or a `std::span`. It is output
/// only: `value` holds no view that was read from it, because `encode` writes over those bytes.
template <detail::output_range_of_bytes R, detail::stands_for_a_data_item T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    append(sink, value);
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
/// calendar, for a `std::variant` that holds no value and for a `cbor::data_item` that is empty or whose
/// bytes changed and are no longer one well-formed item, and `std::bad_alloc` where the allocator of
/// `destination` has no more memory. The program catches it, or the process ends. After an exception,
/// `destination` holds what it held before. It returns the size of `destination` after the item.
/// `destination` is output only: `value` holds no view that was read from it, because the vector moves its
/// bytes when it grows, and `encode` then reads freed memory.
template <byte B, class A, detail::stands_for_a_data_item T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
    detail::blocked_sink<B, A> sink{destination};
    append(sink, value);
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
    requires detail::stands_for_a_data_item<std::remove_cvref_t<decltype(value)>>
constexpr const std::array<std::byte, detail::size_of_the_encoded_item_of<value>> &encode() noexcept
{
    return detail::encoded_item_of<value>;
}

} // namespace structs
} // namespace cbor

#endif
