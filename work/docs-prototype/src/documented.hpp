// The proposed form of the comments, on declarations that the library already has. In the library, these comments
// stand at the functions themselves. The names behind \par are the elements with which the C++ standard describes
// a function ([structure.specifications]).
#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

namespace cbor
{
namespace structs
{

/// write a value as CBOR
///
/// \param[out] destination The bytes of `value` are appended here.
/// \param value What is written.
/// \par Constraints
/// `T` is a number, a text, a time, a container of these, or a struct of these.
/// \par Effects
/// Appends `value` to `destination` as one data item. Every number and every length gets the shortest form that
/// keeps the value (RFC 8949, section 4.1). A struct becomes a map with the names of its members.
/// \returns The size of `destination` after the item.
/// \throws std::invalid_argument `value` holds something that CBOR cannot hold, such as a date that is not in the
/// calendar. `destination` then holds what it held before.
template <byte B, class A, detail::stands_for_a_data_item T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value);

/// read the first data item of a message into a value
///
/// \param encoded The message. Any contiguous range of bytes works, such as a `std::vector` or a `std::span`.
/// \param[out] value What was read. After an error it holds `T{}`.
/// \par Constraints
/// `T` owns its content. A type with a `std::string_view` points into `encoded`, and then no temporary is taken.
/// \par Effects
/// Reads the first data item of `encoded` into `value`. The bytes after the item are not read. A key of a map
/// that the struct does not have is passed.
/// \returns After a success, `offset` is the count of bytes that the item took. After an error, `ec` is its code
/// and `offset` its place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \retval duplicate_key A key stands twice in one map.
/// \retval incorrect_type The message holds another type than the member.
/// \retval indefinite_length An item does not state its length at its start.
/// \retval invalid_utf8 A `std::u8string` is not UTF-8. This is checked in a hardened build.
/// \retval key_not_found A member of the struct is missing in the message.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval result_out_of_range A number does not fit into the member.
/// \retval unexpected_end The message ends inside the data item.
template <range_of_bytes R, detail::stands_for_a_data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value);

/// read one value out of a message
///
/// \tparam path The place of the value in the message, such as `"$.places[1]"`.
/// \param encoded The message.
/// \param[out] value The one value that the path names. After an error it holds `T{}`.
/// \param indices One index for each pair of braces in the path.
/// \par Mandates
/// `path` is a JSONPath query (RFC 9535), and there is one index for each pair of braces in it.
/// \par Effects
/// Reads the item that `path` names in `encoded` into `value`. The items before it are passed and the items after
/// it are not read. A pair of braces in the place of an index, as in `"$.places[{}]"`, takes the index from
/// `indices`.
/// \returns After a success, `offset` is the place of the item. After an error, `ec` is its code.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \retval duplicate_key A key stands twice in one map.
/// \retval incorrect_type The message holds another type than `value`, or than the path states.
/// \retval indefinite_length An item does not state its length at its start.
/// \retval invalid_utf8 A `std::u8string` is not UTF-8. This is checked in a hardened build.
/// \retval key_not_found A member of the struct is missing in the message.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval path_not_found The message has no item at the path.
/// \retval result_out_of_range A number does not fit into `value`.
/// \retval unexpected_end The message ends before the end of the item.
template <path_expression path, range_of_bytes R, detail::stands_for_a_data_item T, detail::index_argument... Indices>
    requires detail::names_one_item_with<path, Indices...> && (!detail::holds_a_view<T>)
constexpr const decode_result at_path(const R &encoded, T &value, const Indices... indices);

} // namespace structs

namespace schema
{

/// write a struct with a fixed place for each member
///
/// \param[out] destination The bytes of `value` are appended here.
/// \param value What is written.
/// \par Constraints
/// `T` is a struct with a tag number, which `CBOR_DEFINE_TYPE` states. Both programs know the struct.
/// \par Effects
/// Appends `value` to `destination` as one data item, which any CBOR decoder reads. The names of the members are not
/// in the message.
/// \returns The size of `destination` after the item.
/// \throws std::invalid_argument `value` holds something that CBOR cannot hold, such as a date that is not in the
/// calendar. `destination` then holds what it held before.
/// \throws std::length_error The item has more bytes than a `std::uint32_t` counts.
template <byte B, class A, detail::schema_struct_of_dynamic_size T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value);

/// read a message into the struct that it was written from
///
/// \param encoded The message. Any contiguous range of bytes works, such as a `std::vector` or a `std::span`.
/// \param[out] value What was read. After an error it holds `T{}`.
/// \par Constraints
/// `T` owns its content. A `T` with a `std::string_view` points into `encoded`, and then no temporary is taken.
/// \par Effects
/// Reads the data item at the start of `encoded` into `value`. Each type, each length and each count is checked. The
/// members stand in the order of `T`.
/// \returns After a success, `offset` is the count of bytes that the item took. After an error, `ec` is its code
/// and `offset` its place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \par Remarks
/// The bytes of a `std::string` are not checked to be UTF-8.
/// \retval incorrect_type The message was written from another struct.
/// \retval invalid_utf8 A `std::u8string` is not UTF-8. This is checked in a hardened build.
/// \retval result_out_of_range The message names an alternative that the `std::variant` does not have.
/// \retval unexpected_end The message ends inside the data item.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value);

/// read a message of a program that you trust
///
/// \param encoded The message.
/// \param[out] value What was read. After an error it holds `T{}`.
/// \par Constraints
/// `T` owns its content.
/// \par Effects
/// Reads as `cbor::schema::decode` does, and does not check a type. Each length and each count is still checked, so
/// no byte outside `encoded` is read.
/// \returns After a success, `offset` is the count of bytes that the item took. After an error, `ec` is its code
/// and `offset` its place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \par Remarks
/// A message that was written from another struct can give wrong values without an error. Take
/// `cbor::schema::decode` for a message from outside.
/// \retval incorrect_type The members do not stand in the order of `T`.
/// \retval result_out_of_range The message names an alternative that the `std::variant` does not have.
/// \retval unexpected_end The message ends inside the data item.
template <range_of_bytes R, detail::schema_struct_of_dynamic_size T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result unverified_decode(const R &encoded, T &value);

/// read one member without the others
///
/// \tparam path The place of the member in the struct, such as `"$.places[1]"`.
/// \tparam T The struct that the message was written from.
/// \param encoded The message.
/// \param[out] value The one member that the path names. After an error it holds `V{}`.
/// \param indices One index for each pair of braces in the path.
/// \par Mandates
/// `T` has the member that `path` names, and there is one index for each pair of braces in it.
/// \par Effects
/// Goes to the place of the member and reads it into `value`. The other members are not read. The type of each item
/// on the way is checked, and each index against the count of its array.
/// \returns After a success, `offset` is the place of the member. After an error, `ec` is its code and `offset` its
/// place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \retval incorrect_type The message was written from another struct.
/// \retval invalid_utf8 A `std::u8string` is not UTF-8.
/// \retval path_not_found The array has no element at the index, or a `std::optional` on the way is empty.
/// \retval result_out_of_range The message names an alternative that the `std::variant` does not have.
/// \retval unexpected_end The message ends before the end of the member.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::names_one_item_with<path, Indices...> && (!detail::holds_a_view<V>)
constexpr const decode_result at_path(const R &encoded, V &value, const Indices... indices);

/// read one member of a message of a program that you trust
///
/// \tparam path The place of the member in the struct, such as `"$.places[1]"`.
/// \tparam T The struct that the message was written from.
/// \param encoded The message.
/// \param[out] value The one member that the path names. After an error it holds `V{}`.
/// \param indices One index for each pair of braces in the path.
/// \par Mandates
/// `T` has the member that `path` names, and there is one index for each pair of braces in it.
/// \par Effects
/// Reads as `cbor::schema::at_path` does, and does not check a type. Each place and each index is still checked, so
/// no byte outside `encoded` is read.
/// \returns After a success, `offset` is the place of the member. After an error, `ec` is its code and `offset` its
/// place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \par Remarks
/// A message that was written from another struct can give a wrong value without an error. Take
/// `cbor::schema::at_path` for a message from outside.
/// \retval incorrect_type The parts of the member do not stand in the order of its type.
/// \retval path_not_found The array has no element at the index, or a `std::optional` on the way is empty.
/// \retval result_out_of_range The message names an alternative that the `std::variant` does not have.
/// \retval unexpected_end The message ends before the end of the member.
template <path_expression path, detail::schema_struct T, range_of_bytes R, class V,
          detail::index_argument... Indices>
    requires detail::names_one_item_with<path, Indices...> && (!detail::holds_a_view<V>)
constexpr const decode_result unverified_at_path(const R &encoded, V &value, const Indices... indices);

/// change one member in the bytes of a message
///
/// \tparam path The place of the member in the struct, such as `"$.id"`.
/// \tparam T The struct that the message was written from.
/// \param[out] encoded The message. It keeps its size.
/// \param member The new value.
/// \par Constraints
/// The member has a fixed size, such as a number, and `V` is its type.
/// \par Effects
/// Writes `member` over the bytes of the member that `path` names. No other byte changes. After an error nothing was
/// written.
/// \returns After a success, `offset` is the place of the member. After an error, `ec` is its code and `offset` its
/// place.
/// \throws std::invalid_argument `member` is a date that is not in the calendar. Then nothing was written.
/// \retval incorrect_type The message was written from another struct.
/// \retval unexpected_end The message is shorter than the struct.
template <path_expression path, detail::schema_struct T, byte B, class A, class V>
    requires detail::names_an_item_of_fixed_place<T, path> &&
             std::same_as<V, typename detail::item_at_the_path<T, path, 0>::type>
constexpr const decode_result replace_at_path(std::vector<B, A> &encoded, const V &member);

} // namespace schema

/// show a message as text
///
/// \param[out] text The text of the item is appended here.
/// \param encoded The bytes that start with a data item.
/// \par Effects
/// Appends the first data item of `encoded` to `text` in the diagnostic notation of CBOR (EDN). The bytes after the
/// item are not read.
/// \returns After a success, `offset` is the count of bytes that the item took. After an error, `ec` is its code
/// and `offset` its place, and `text` holds what it held before.
/// \throws std::bad_alloc The text has no memory.
/// \throws std::invalid_argument `encoded` lies in `text`.
/// \retval indefinite_length An item does not state its length at its start.
/// \retval invalid_utf8 A text is not UTF-8.
/// \retval nested_too_deep More than 128 arrays, maps and tags stand inside each other.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval unexpected_end The bytes end inside the data item.
template <range_of_bytes R> const decode_result diagnose(std::string &text, const R &encoded);

/// find the end of the first data item
///
/// \param encoded The bytes that start with a data item.
/// \par Effects
/// Checks that the first data item of `encoded` is well-formed (RFC 8949, section 3) and finds its end. The next
/// item of a CBOR sequence (RFC 8742) starts there.
/// \returns After a success, `offset` is the size of the item. After an error, `ec` is its code and `offset` its
/// place.
/// \par Complexity
/// Linear in the size of the item.
/// \retval indefinite_length An item does not state its length at its start.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval unexpected_end The bytes end inside the data item.
template <range_of_bytes R> constexpr const decode_result doc_end(const R &encoded) noexcept;

/// read a time or a period at the start of a text
///
/// \param text The text, such as a line of a log. What stands behind the time is not read.
/// \param[out] value What was read: a `cbor::date_time`, a `cbor::period` or a `cbor::local_period`. After an error
/// it is empty.
/// \par Effects
/// Reads the time at the start of `text` into `value`, as `std::from_chars` reads a number. The form is the one of
/// RFC 3339, such as `2026-12-31T05:12:07.5+01:00`. As in the logs of many programs, a blank can stand in the place of
/// the `T`, a comma can start the fraction, and the seconds and the offset from UTC can be absent. A period is a start,
/// a slash and an end. One of the two can be a duration, such as `PT15M`, `PT1H30M` or `P7D`, but not one of months or
/// years.
/// \returns After a success, `offset` is the count of characters that were read. After an error, `offset` is zero and
/// `ec` is its code.
/// \par Remarks
/// `cbor::date_time` has `local`, which is what the clock of the text shows, and `get_sys_time()`, which is the time in
/// UTC and is empty where the text names no offset. `cbor::period` and `cbor::local_period` are the two kinds of
/// `basic_period`: in the first each time names its offset, and in the second none does. Its `contains` says whether a
/// time is in it. The start is in it and the end is not.
/// \retval invalid_argument The text does not start with a time, a letter or a digit stands directly behind the time,
/// the calendar does not have the day, or the end of a period is before its start.
/// \retval result_out_of_range The time is not between the years 1677 and 2262, or its fraction is finer than a
/// nanosecond.
constexpr const decode_result from_chars(std::string_view text, date_time &value) noexcept;

/// \overload
template <class TimePoint>
constexpr const decode_result from_chars(std::string_view text, basic_period<TimePoint> &value) noexcept;

} // namespace cbor
