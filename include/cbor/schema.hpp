// cbor::schema: a plain struct of the user becomes CBOR in which every item has one fixed size, so the place
// of each member is known at compile time (RFC 8949, section 3). The bytes are well-formed and valid CBOR;
// they are not deterministically encoded in the sense of section 4.2, because a number keeps the width of its
// type. https://www.rfc-editor.org/rfc/rfc8949
#ifndef CBOR_SCHEMA_HPP
#define CBOR_SCHEMA_HPP

#include "detail/schema_path.hpp"
#include "detail/schema_views.hpp"
#include "detail/schema_write.hpp"
#include "detail/sink.hpp"
#include "types.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <vector>

#if defined(WITH_GMP)
#include "gmp.hpp"
#endif

namespace cbor
{

namespace schema
{

/// Reads the members of a `T` where they lie in the message, each at the moment of its use, with no copy and
/// no object of `T`. `T` is the struct that `encode` takes. `decode(encoded, view)` or
/// `unverified_decode(encoded, view)` binds it to a message.
///
///     cbor::schema::view<lot> parked;
///     auto r = cbor::schema::unverified_decode(encoded, parked);
///     if (!r)
///         return r;
///     for (auto car : parked.get<&lot::cars>())
///         sum += car.get<&car::weight>();
///     if (!parked)
///         return parked.result();
///
/// A read never leaves the message. Where an item does not lie inside the message, the view keeps the first
/// error, the read gives an empty text, an empty list or some value of the type, and each loop over elements
/// of dynamic size ends by itself. The bytes of the message live as long as the view, and the view lives as
/// long as each item that came from it. Another decode into the view ends the use of these items. One thread
/// uses a view at a time. The view is read and is not written.
template <detail::schema_struct T> class view
{
    detail::viewed_message message;

    template <range_of_bytes R, detail::schema_struct U>
        requires std::ranges::borrowed_range<R>
    friend constexpr const decode_result decode(R &&encoded, view<U> &value);
    template <range_of_bytes R, detail::schema_struct U>
        requires std::ranges::borrowed_range<R>
    friend constexpr const decode_result unverified_decode(R &&encoded, view<U> &value);

  public:
    constexpr view() noexcept = default;
    view(const view &) = delete;
    view &operator=(const view &) = delete;
    constexpr ~view() = default;

    /// Gives the member that `Member` names, as in `get<&car::weight>()`. A member of a fixed size comes as
    /// itself, a text as a `std::string_view`, a byte string as a `std::span<const std::byte>`, and a struct
    /// of dynamic size as an object with the same `get`. A container comes as a range of its elements, with
    /// `size`, `empty` and `operator[]`; an element of a map is a `std::pair` of the key and the value. A
    /// `std::optional`, a `std::variant` and a `std::tuple` come as themselves and hold what is read in
    /// place.
    template <auto Member>
        requires detail::member_on_the_wire<T, Member>
    constexpr auto get() &
    {
        return detail::struct_in_place<T>{message.bytes, detail::report_at_the_entry{message.bytes, &message}}
            .template get<Member>();
    }
    /// Does not compile: the items that come from a view end with it.
    template <auto Member> constexpr auto get() && = delete;

    /// Gives the first error of the decode and of all reads since then, or a success. The offset of an error
    /// is the place in the message that names the item outside; the offset of a success is the size of the
    /// message. A view that no decode has bound holds an error.
    constexpr const decode_result result() const noexcept { return message.first_error; }
    /// Says whether no error happened, as `result` does.
    constexpr explicit operator bool() const noexcept { return !message.has_an_error(); }
};

/// Writes `value` to the start of `destination` as one data item of a fixed size. It throws
/// `std::invalid_argument` for a `std::chrono::year_month_day` that is no date of the calendar. `destination`
/// is a contiguous range of bytes of a fixed size that outlives the call, such as a `std::array`, a C array
/// or a `std::span`.
template <detail::output_range_of_bytes R, detail::schema_struct_of_fixed_size T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    sink.put(detail::encoded(value));
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value` to `destination` as one data item of a fixed size. It throws `std::invalid_argument` for a
/// `std::chrono::year_month_day` that is no date of the calendar; `destination` then holds what it held
/// before. It returns the size of `destination` after the item.
template <byte B, class A, detail::schema_struct_of_fixed_size T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    if constexpr (std::same_as<B, std::byte>) {
        constexpr std::size_t size = detail::encoded_size_of<T>();
        detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
        detail::growing_sink<B, A> sink{destination};
        detail::store<T, 0>(sink.room_for(size).template first<size>(), value);
        guard.is_kept = true;
    } else {
        detail::growing_sink<B, A> sink{destination};
        sink.put(detail::encoded(value));
    }
    return {destination.size(), errc{}};
}

/// Writes `value`, which has a member of dynamic size, to the start of `destination` as one data item. It
/// throws `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and
/// `std::invalid_argument` for a `std::u8string` whose content is not UTF-8, for a `std::variant` that holds
/// no value and for a `std::chrono::year_month_day` that is no date of the calendar. Every struct is written
/// behind its tag. A type of `std::chrono` needs `#include <cbor/chrono.hpp>`. A time and a duration finer
/// than `std::chrono::sys_seconds` are an item of RFC 9581 with the whole seconds in 8 bytes and the fraction
/// in 4 bytes; `decode` refuses a fraction of a whole second or more, which `cbor::structs::decode` carries
/// into the seconds. A `std::deque`, a `std::list` and a `std::span` of const elements are written as a
/// `std::vector` of the same elements is; a `std::span` of elements is written and is not read. `destination`
/// is a contiguous range of bytes of a fixed size that outlives the call, such as a `std::array`, a C array
/// or a `std::span`.
template <detail::output_range_of_bytes R, detail::schema_struct_of_dynamic_size T>
[[nodiscard]] constexpr const encode_result encode(R &&destination, const T &value)
{
    detail::throw_a_length_error_unless_a_uint32_counts_the_bytes_of(value);
    detail::fixed_sink<std::ranges::range_value_t<R>> sink{std::span{destination}};
    detail::put_schema(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    if (sink.is_too_small) [[unlikely]]
        return {0, errc::value_too_large};
    return {sink.size, errc{}};
}

/// Appends `value`, which has a member of dynamic size, to `destination` as one data item. It throws
/// `std::length_error` for an item of more bytes than a `std::uint32_t` counts, and `std::invalid_argument`
/// for a `std::u8string` whose content is not UTF-8, for a `std::variant` that holds no value and for a
/// `std::chrono::year_month_day` that is no date of the calendar; `destination` then holds what it held
/// before. Every struct is written behind its tag. It returns the size of `destination` after the item.
template <byte B, class A, detail::schema_struct_of_dynamic_size T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value)
{
    detail::throw_a_length_error_unless_a_uint32_counts_the_bytes_of(value);
    detail::size_that_comes_back_after_a_throw<std::vector<B, A>> guard{destination};
    detail::growing_sink<B, A> sink{destination};
    detail::put_schema(sink, value);
    detail::throw_for_a_wrong_value_in(sink);
    guard.is_kept = true;
    return {destination.size(), errc{}};
}

/// Reads the data item at the start of `encoded` into `value`, and checks that each member has the type that
/// `T` states. `encoded` may be longer than the item. After an error, `value` holds `T{}`. Every struct
/// stands behind its tag, also where its tag is a `cbor::optional_tag`: a peer that sends no tag is refused.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr const decode_result decode(const R &encoded, T &value) noexcept
{
    return detail::decode_the_item_of_fixed_size<true>(detail::bytes_of(encoded), value);
}

/// Reads the data item at the start of `encoded` into `value` for a peer that the program trusts. It checks
/// only that the item lies inside `encoded`. It does not check a type: where a head is not the one that `T`
/// states, the member gets some value of its type. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_fixed_size T>
CBOR_FLATTEN constexpr const decode_result unverified_decode(const R &encoded, T &value) noexcept
{
    return detail::decode_the_item_of_fixed_size<false>(detail::bytes_of(encoded), value);
}

/// Reads a `T` that has a text or a `std::vector` in it, and checks each type, each length and each count.
/// The members stand in the order of `T`; a message that keeps another order is refused. The bytes of a text
/// are not checked to be UTF-8. After an error, `value` holds `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &&encoded, T &value) = delete;

/// The same read into a `value` that then points into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<true>(detail::bytes_of(encoded), value);
}

/// Reads a `T` that has a text or a `std::vector` in it for a peer that the program trusts. It checks that
/// each length and each count lies inside `encoded` and that the members stand in the order of `T`. It does
/// not check a type, and it does not check that a `std::u8string` is UTF-8. After an error, `value` holds
/// `T{}`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result unverified_decode(const R &encoded, T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result unverified_decode(const R &&encoded, T &value) = delete;

/// The same read into a `value` that then points into `encoded`.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result unverified_decode(const R &encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result unverified_decode(const R encoded CBOR_CAPTURED_BY(value), T &value)
{
    return detail::decode_schema_from<false>(detail::bytes_of(encoded), value);
}

/// Binds `value` to the data item at the start of `encoded`, and checks each type, each length and each count
/// of the whole item once, with no object of `T`. A key that stands twice in a set or a map is not an error
/// here. After an error, `value` holds the same error. A temporary that owns its bytes does not compile as
/// `encoded`. `at_path` with an index copies one element into an object.
template <range_of_bytes R, detail::schema_struct T>
    requires std::ranges::borrowed_range<R>
constexpr const decode_result decode(R &&encoded CBOR_CAPTURED_BY(value), view<T> &value)
{
    return detail::reader_of_a_view::read<true, T>(detail::bytes_of(encoded), value.message);
}

/// The same for a peer that the program trusts. It finds the end of the item and checks no element: a read
/// through the view that would leave the message gives the error. The items of a hostile message can lie on
/// one another, and loops inside loops then take the time of the product of their counts; `decode` refuses
/// such a message.
template <range_of_bytes R, detail::schema_struct T>
    requires std::ranges::borrowed_range<R>
constexpr const decode_result unverified_decode(R &&encoded CBOR_CAPTURED_BY(value), view<T> &value)
{
    return detail::reader_of_a_view::read<false, T>(detail::bytes_of(encoded), value.message);
}

/// Reads the one member that `path` names in a `T` at the start of `encoded` into `value`, with no read of
/// the other members: `cbor::schema::at_path<"$.cars[500].engine.cc", lot>(encoded, cc)`. A name that `T`
/// does not have does not compile. An index is checked against the count of its array. A pair of braces in
/// the place of an index, as in `"$.cars[{}].engine.cc"`, takes the index from `indices`, one for each pair
/// in the order of the path; a negative index counts from the end, and a count of indices that is not the
/// count of pairs does not compile. It checks the type
/// of each item that it reads. After an error, `value` holds `V{}`. After a success, the offset of the
/// result is the place of the member.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) &&
            (!path.selects_several_items())
constexpr const decode_result at_path(const R &encoded, V &value, const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R &&encoded, V &value, const Indices... indices) = delete;

/// The same read into a `value` that then points into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(value), V &value,
                                      const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(value), V &value,
                                      const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<true, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The read of one member for a peer that the program trusts. It checks that each place lies inside
/// `encoded` and each index against the count of its array; it does not check a type or that a
/// `std::u8string` is UTF-8.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires(!detail::holds_a_view<V>) && (sizeof...(Indices) == path.count_of_arguments()) &&
            (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &encoded, V &value, const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &&encoded, V &value,
                                                 const Indices... indices) = delete;

/// The same read into a `value` that then points into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && (!std::ranges::view<std::remove_cv_t<R>>) &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R &encoded CBOR_CAPTURED_BY(value), V &value,
                                                 const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::holds_a_view<V> && std::ranges::view<R> && std::ranges::borrowed_range<R> &&
             (sizeof...(Indices) == path.count_of_arguments()) && (!path.selects_several_items())
constexpr const decode_result unverified_at_path(const R encoded CBOR_CAPTURED_BY(value), V &value,
                                                 const Indices... indices)
{
    const auto bytes = detail::bytes_of(encoded);
    return detail::read_at_the_schema_path<false, false, path, 0, T>(
        bytes, bytes, std::tuple<Indices...>{indices...}, value);
}

/// Calls `each` once for every item that `path` names in a `T` at the start of `encoded`, in the order of the
/// bytes: `cbor::schema::at_path<"$.cars[*].engine.cc", lot>(encoded, each)`. This form is taken where `path`
/// holds a wildcard selector (a star in brackets or after a dot) or an array slice selector
/// (`start:end:step` in brackets, each part optional, as RFC 9535 section 2.3.4 says; a negative step does
/// not compile), on a `std::vector`, a `std::deque`, a `std::list`, a `std::span` or a `std::array`. `each`
/// takes the member that `path` names: a text as a `std::string_view`, a byte string as a `std::span<const
/// std::byte>`, every other type as a reference to const, which is valid during the call only; what `each`
/// returns is ignored. It checks the type of each item that it reads. The walk goes forward only: an element
/// or a member that starts before the end of the bytes that the walk has read is an error, so the work is
/// bounded by the size of `encoded`. An element in which a `std::optional` on the way is empty, or which has
/// no element at an index of `path`, gives no call and no error. The call ends at the first error, after the
/// calls for the items before it. After a success, the offset of the result is the place of the first
/// container that a selector stands on.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
                 detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
                 (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same for a member that `each` gets as a view into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
             (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<true, T, path>(detail::bytes_of(encoded), each,
                                                                        std::tuple<Indices...>{indices...});
}

/// The walk for a peer that the program trusts. It checks that each place lies inside `encoded`, each index
/// and each selector against the count of its container, and that the walk goes forward only; it does not
/// check a type.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             (!detail::holds_a_view<detail::leaf_of_the_walk<T, path>>) &&
             (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
                 detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
                 (!std::ranges::view<std::remove_cv_t<R>>) &&
                 (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &&encoded, F &&each,
                                                 const Indices... indices) = delete;

/// The same for a member that `each` gets as a view into `encoded`.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> &&
             (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R &encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires detail::takes_each_item_of_the_walk<T, path, std::remove_reference_t<F>> &&
             detail::holds_a_view<detail::leaf_of_the_walk<T, path>> && std::ranges::view<R> &&
             std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result unverified_at_path(const R encoded, F &&each, const Indices... indices)
{
    return detail::call_for_each_item_at_the_schema_path<false, T, path>(detail::bytes_of(encoded), each,
                                                                         std::tuple<Indices...>{indices...});
}

/// Overwrites the one member that `path` names in the `T` at the start of `encoded` with `member`, where the
/// bytes stand: `cbor::schema::replace_at_path<"$.engine.cc", car>(encoded, cc)`. No other byte changes, and
/// the bytes keep their size. `path` holds names of members of a fixed size and written indices into a
/// `std::array` of items, and the member that it names has a fixed size; a path through a text, a
/// `std::vector`, a `std::deque`, a `std::list`, a `std::span`, a `std::optional` or a `std::variant`, and an
/// element of a `std::array` of numbers, do not compile. `member` has the type of the member exactly. It
/// checks that the fixed part of `T` lies inside `encoded`, and the heads that the checked read of the same
/// path compares: of each struct and `std::array` on the way, and of the member; it does not check the other
/// members. After an error nothing was written. After a success, the offset of the result is the place of the
/// member. It throws `std::invalid_argument` for a `std::chrono::year_month_day` that is no date of the
/// calendar, and then nothing was written. A `std::span` of a fixed extent below the size of the fixed part
/// of `T` does not compile.
template <path_expression path, detail::schema_struct T, byte B, std::size_t N, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr const decode_result replace_at_path(std::span<B, N> encoded, const V &member)
{
    constexpr std::size_t size = detail::size_of_the_fixed_part<T>();
    constexpr std::size_t place = detail::item_at_the_path<T, path, 0>::place;
    constexpr std::size_t size_of_the_member = detail::encoded_size_of<V>();
    detail::front_and_rest<B> fixed = detail::split_at(detail::start_at(std::span<const B>{encoded}), size);
    if (!fixed.rest()) [[unlikely]]
        return {encoded.size(), errc::unexpected_end};
    detail::heads_are_compared<B, size> heads{fixed.front().template first<size>()};
    if (!detail::visit_the_heads_on_the_way<T, path, 0, 0>(heads)) [[unlikely]] {
        detail::first_place_that_fails<detail::heads_are_compared<B, size>> first_wrong_head{heads};
        detail::visit_the_heads_on_the_way<T, path, 0, 0>(first_wrong_head);
        return {first_wrong_head.found, errc::incorrect_type};
    }
    const std::array<std::byte, size_of_the_member> bytes = detail::encoded(member);
    const std::span<B, size_of_the_member> at_the_member =
        encoded.template first<size>().template subspan<place, size_of_the_member>();
    detail::copy_as(std::span<const std::byte>{bytes}, std::span<B>{at_the_member});
    return {place, errc{}};
}

/// The same for the bytes of a `std::vector`, which keeps its size.
template <path_expression path, detail::schema_struct T, byte B, class A, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr const decode_result replace_at_path(std::vector<B, A> &encoded, const V &member)
{
    return replace_at_path<path, T>(std::span<B>{encoded}, member);
}

} // namespace schema
} // namespace cbor

#endif
