// cbor::structs::at_path: the values of a data item that a JSONPath query names (RFC 9535). It reads name and
// index selectors into one value, several paths into several values, and wildcard and slice selectors into a
// call for each item; it refuses every other selector. https://www.rfc-editor.org/rfc/rfc9535
#ifndef CBOR_PATH_HPP
#define CBOR_PATH_HPP

#include "detail/path_walk.hpp"
#include "structs.hpp"

#include <array>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

namespace cbor
{
namespace structs
{

/// Reads the one item that `path` names in the first data item of `encoded` into `value`. A name selects a
/// text key of a map, the first that matches. An index selects an element of an array, from the end when it
/// is negative, and an integer key of a map. A pair of braces in the place of an index, as in
/// `"$.cars[{}].cc"`, takes the index from `indices`, one for each pair in the order of the query, as a
/// replacement field of `std::format` takes its argument; with braces the query is no query of RFC 9535. A
/// count of indices that is not the count of pairs does not compile. After an error, `value` holds `T{}`.
/// After a success, the offset of the result is the place of the item. Bytes after the item are not read.
template <path_expression path, range_of_bytes R, detail::stands_for_a_data_item T,
          detail::index_argument... Indices>
    requires(!path.selects_several_items()) && (!detail::holds_a_view<T>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, T &value, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// Does not compile: a view points into `encoded`, so `encoded` is const and has a name, or is a view itself.
template <path_expression path, detail::message_that_ends_or_changes R, detail::stands_for_a_data_item T,
          detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> &&
                (sizeof...(Indices) == path.count_of_arguments())
void at_path(R &&, T &, Indices...) = CBOR_DELETED("cbor: a view needs a const message or a span");

/// The same read into a `value` that then points into `encoded`, which is an object that the program declared
/// const. `encoded` is input only, as `cbor::structs::decode` says.
template <path_expression path, range_of_bytes R, detail::stands_for_a_data_item T,
          detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(value), T &value,
                                      const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, detail::stands_for_a_data_item T,
          detail::index_argument... Indices>
    requires(!path.selects_several_items()) && detail::holds_a_view<T> && std::ranges::view<R> &&
            std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(value), T &value,
                                      const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::read_at_the_path(path.view(), path.steps(),
                                    std::span<const detail::path_argument>{arguments},
                                    detail::bytes_of(encoded), value);
}

/// Reads the one item that `path` names in the first data item of `encoded` into `value`, for a `path` that
/// the program knows at run time only: `cbor::structs::at_path(encoded, value, path)`. It gives what the form
/// with the path as a template argument gives. `path` holds name and index selectors, and no wildcard, no
/// slice and no pair of braces. A text that is no such path is `errc::not_valid_path`, and a path of more
/// than 32 segments is `errc::nested_too_deep`; the offset is then a place in `path`, and no byte of
/// `encoded` was read. After an error, `value` holds `T{}`. The path takes no memory from the heap.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result at_path(const R &encoded, T &value, const std::string_view path)
{
    return detail::parse_the_path_and_read(path, detail::bytes_of(encoded), value);
}

/// Does not compile: a view points into `encoded`, so `encoded` is const and has a name, or is a view itself.
template <detail::message_that_ends_or_changes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T>
void at_path(R &&, T &, std::string_view) = CBOR_DELETED("cbor: a view needs a const message or a span");

/// The same read into a `value` that then points into `encoded`, which is an object that the program declared
/// const.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T> && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(value), T &value,
                                      const std::string_view path)
{
    return detail::parse_the_path_and_read(path, detail::bytes_of(encoded), value);
}

/// The same read from the bytes that the view `encoded` points at.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires detail::holds_a_view<T> && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(value), T &value,
                                      const std::string_view path)
{
    return detail::parse_the_path_and_read(path, detail::bytes_of(encoded), value);
}

/// Reads the one item that `path` names in the first data item of the message in `both` into the value in
/// `both`: `cbor::owning<std::string_view> name{std::move(buffer)}; cbor::structs::at_path<"$.name">(name);`.
/// The rest is as `cbor::structs::decode` of a `cbor::owning` says.
template <path_expression path, detail::stands_for_a_data_item T, class Bytes,
          detail::index_argument... Indices>
    requires(!path.selects_several_items()) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(owning<T, Bytes> &both, const Indices... indices)
{
    return detail::reader_of_an_owning::read(
        both, [=](const auto bytes, T &value) { return structs::at_path<path>(bytes, value, indices...); });
}

/// The same read for a `path` that the program knows at run time only.
template <detail::stands_for_a_data_item T, class Bytes>
constexpr const decode_result at_path(owning<T, Bytes> &both, const std::string_view path)
{
    return detail::reader_of_an_owning::read(
        both, [path](const auto bytes, T &value) { return structs::at_path(bytes, value, path); });
}

/// Reads the item that each of several paths names in the first data item of `encoded`, in one pass over the
/// bytes: `cbor::structs::at_path<"$.id", "$.text", "$.user.name">(encoded, id, text, name)`. There are as
/// many values as paths, and each value is filled from its path. The result is the one that `at_path` gives
/// for each path and its value in the order of the paths: the first error ends the call, and every value then
/// holds `T{}`. A value that is a `std::optional` becomes empty where the item of its path is not there; for
/// any other value that is the error `path_not_found`. An item of another kind on the way of a path is an
/// error for every value. Among several paths none holds a wildcard, a slice or a pair of braces, none is the
/// same as another and none is the start of another; such a call does not compile. An array that a path
/// enters with an index from its end is read once for each path. After a success, the offset of the result is
/// the place of the item of the first path, or zero where that item is not there. Bytes after the last item
/// that a path names are not read.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::stands_for_a_data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (!(detail::holds_a_view<Ts> || ...))
constexpr const decode_result at_path(const R &encoded, Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// Does not compile: a view points into `encoded`, so `encoded` is const and has a name, or is a view itself.
template <path_expression first, path_expression second, path_expression... more,
          detail::message_that_ends_or_changes R, detail::stands_for_a_data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
                (detail::holds_a_view<Ts> || ...)
void at_path(R &&, Ts &...) = CBOR_DELETED("cbor: a view needs a const message or a span");

/// The same read into values of which one or more then point into `encoded`, which is an object that the
/// program declared const.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::stands_for_a_data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (detail::holds_a_view<Ts> || ...) && (!std::ranges::view<std::remove_cv_t<R>>)
constexpr const decode_result at_path(const R &encoded CBOR_CAPTURED_BY(values), Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// The same read from the bytes that the view `encoded` points at.
template <path_expression first, path_expression second, path_expression... more, range_of_bytes R,
          detail::stands_for_a_data_item... Ts>
    requires(sizeof...(more) + 2 == sizeof...(Ts)) && (!first.selects_several_items()) &&
            (detail::holds_a_view<Ts> || ...) && std::ranges::view<R> && std::ranges::borrowed_range<R>
constexpr const decode_result at_path(const R encoded CBOR_CAPTURED_BY(values), Ts &...values)
{
    return detail::read_at_several_paths<first, second, more...>(detail::bytes_of(encoded), values...);
}

/// Calls `each` once for every item that `path` names in the first data item of `encoded`, in the order of
/// the bytes: `cbor::structs::at_path<"$.cars[*].cc">(encoded, each)`. This form is taken where `path` holds
/// a wildcard selector (a star in brackets or after a dot) or an array slice selector (`start:end:step` in
/// brackets, each part optional, as RFC 9535 section 2.3.4 says; a negative step does not compile). `each`
/// takes one parameter, whose type says as what each item is read; the reference that it gets is valid during
/// the call only, and what `each` returns is ignored. An element that does not hold the item that the rest of
/// `path` names gives no call and no error. An item of another kind than `path` states is an error, where RFC
/// 9535 selects nothing: a selector on an item that is no array, a name on an item that is no map and no
/// array, and an item that is not of the type of the parameter; so a wildcard on a map is an error. A name on
/// an array is an item that is not there. The call ends at the first error, after the calls for the items
/// before it. After a success, the offset of the result is the place of the first array that a selector
/// stands on.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::stands_for_a_data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            (!detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// Does not compile: a temporary that owns its bytes ends before the view into it is used.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
                detail::stands_for_a_data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
                detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> &&
                (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same for an `each` whose parameter is a view into `encoded`. A temporary that owns its bytes does not
/// compile as `encoded`.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::stands_for_a_data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// The same from the bytes that the view `encoded` points at.
template <path_expression path, range_of_bytes R, class F, detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::stands_for_a_data_item<detail::parameter_of<std::remove_reference_t<F>>> &&
            detail::holds_a_view<detail::parameter_of<std::remove_reference_t<F>>> && std::ranges::view<R> &&
            std::ranges::borrowed_range<R> && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_each_item_at_the_path(path.view(), path.steps(),
                                                  std::span<const detail::path_argument>{arguments},
                                                  detail::bytes_of(encoded), each);
}

/// Calls `each` once for every item that `path` selects, with the items that the further paths name inside
/// that item: `cbor::structs::at_path<"$.statuses[*]", "$.text", "$.user.name">(encoded, [&](std::string_view
/// text, std::string_view name) { ... })`. `path` holds a wildcard or a slice, as in the form with one path
/// and a function. `each` takes one parameter for each further path, in their order; the type of a parameter
/// says as what its item is read, and it is a value or a reference to const. One pass over a selected item
/// fills them. An element that does not hold the item that the rest of `path` names gives no call and no
/// error, as in the form with one path. A selected item that does not hold the item of a further path ends
/// the call with `path_not_found`; where the parameter of that path is a `std::optional`, the call is made
/// with an empty one. An item of another kind than a further path or a parameter states is an error. The call
/// ends at the first error, after the calls for the items before it. A parameter that is a view is valid
/// during the call only. The further paths hold no wildcard, no slice and no pair of braces, none is the same
/// as another and none is the start of another. A function object with a call operator that is a template or
/// that is overloaded has no one signature and does not compile.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            (!detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

/// Does not compile: a temporary that owns its bytes ends before the views into it are used.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
                detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
                detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
                (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &&encoded, F &&each, const Indices... indices) = delete;

/// The same calls with parameters of which one or more point into `encoded`.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
            (!std::ranges::view<std::remove_cv_t<R>>) && (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

/// The same calls from the bytes that the view `encoded` points at.
template <path_expression path, path_expression second, path_expression... more, range_of_bytes R, class F,
          detail::index_argument... Indices>
    requires(path.selects_several_items()) &&
            detail::takes_an_item_for_each_path<std::remove_reference_t<F>, 1 + sizeof...(more)> &&
            detail::one_holds_a_view<typename detail::signature_of<std::remove_reference_t<F>>::type> &&
            std::ranges::view<R> && std::ranges::borrowed_range<R> &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R encoded, F &&each, const Indices... indices)
{
    const std::array<detail::path_argument, sizeof...(Indices)> arguments{
        detail::as_a_path_argument(indices)...};
    return detail::call_for_the_fields_of_each_item<path, second, more...>(
        std::span<const detail::path_argument>{arguments}, detail::bytes_of(encoded), each);
}

} // namespace structs

} // namespace cbor

#endif
