// The proposed form of the comments, on declarations that the library already has. In the library, these comments
// stand at the functions themselves. The names behind \par are the elements with which the C++ standard describes
// a function ([structure.specifications]).
#include <cbor/doc_end.hpp>
#include <cbor/path.hpp>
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
template <byte B, class A, detail::data_item T>
constexpr const encode_result encode(std::vector<B, A> &destination, const T &value);

/// read the first data item of a message into a value
///
/// \param encoded The message. Any contiguous range of bytes works, such as a `std::vector` or a `std::span`.
/// \param[out] value What was read. After an error it holds `T{}`.
/// \par Constraints
/// `T` owns its content. A type with a `std::string_view` is read into a `cbor::owning`.
/// \par Effects
/// Reads the first data item of `encoded` into `value`. The bytes after the item are not read. A key of a map
/// that the struct does not have is passed.
/// \returns After a success, `offset` is the count of bytes that the item took. After an error, `ec` is its code
/// and `offset` its place.
/// \throws std::bad_alloc A container in `value` has no memory.
/// \retval duplicate_key A key stands twice in one map.
/// \retval incorrect_type The message holds another type than the member.
/// \retval indefinite_length An item does not state its length at its start.
/// \retval invalid_utf8 A text is not UTF-8. This is checked in a build `WITH_UTF8CHECKS`.
/// \retval key_not_found A member of the struct is missing in the message.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval result_out_of_range A number does not fit into the member.
/// \retval unexpected_end The message ends inside the data item.
template <range_of_bytes R, detail::data_item T>
    requires(!detail::holds_a_view<T>)
constexpr const decode_result decode(const R &encoded, T &value);

/// read one value out of a message
///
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
/// \retval invalid_utf8 A text is not UTF-8. This is checked in a build `WITH_UTF8CHECKS`.
/// \retval key_not_found A member of the struct is missing in the message.
/// \retval not_well_formed The bytes are not CBOR.
/// \retval path_not_found The message has no item at the path.
/// \retval result_out_of_range A number does not fit into `value`.
/// \retval unexpected_end The message ends before the end of the item.
template <path_expression path, range_of_bytes R, detail::data_item T, detail::index_argument... Indices>
    requires(!path.selects_several_items()) && (!detail::holds_a_view<T>) &&
            (sizeof...(Indices) == path.count_of_arguments())
constexpr const decode_result at_path(const R &encoded, T &value, const Indices... indices);

} // namespace structs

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

} // namespace cbor
