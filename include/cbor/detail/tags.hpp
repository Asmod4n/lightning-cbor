// The tag numbers that a type names, the simple values and the bignum (RFC 8949, sections 3.3, 3.4
// and 3.4.3). https://www.rfc-editor.org/rfc/rfc8949#section-3.4
#ifndef CBOR_DETAIL_TAGS_HPP
#define CBOR_DETAIL_TAGS_HPP

#include "checks.hpp"
#include "macros.hpp"
#include "rfc8949.hpp"

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <utility>
#include <variant>

namespace cbor
{

/// The tag number of a struct, a class or an enumeration, and for a class that is no aggregate the members
/// that go to the wire. `CBOR_DEFINE_TYPE` and `CBOR_DEFINE_TYPE_MEMBERS` write a specialisation. By hand:
/// `template <> struct cbor::describe_members<person> { static constexpr std::uint64_t tag{1500}; static
/// constexpr std::tuple pointers{&person::id, &person::name}; static constexpr std::array<std::string_view,
/// 2> names{"id", "name"}; };`. An aggregate needs the tag number only, and the library finds its members. A
/// partial specialisation describes every instance of a class template. `pointers` names public data members
/// of the class itself; none is const, a reference, a bit-field or a member of an anonymous union. A member
/// that the description leaves out is not read and not written; in an object that the library makes, it has
/// the value that the default constructor gives it. The description stands in the header of the class, before
/// the first use of the class with the library: a description that only some translation units see is a fault
/// that no compiler reports.
template <class T> struct describe_members {
    using is_the_primary_template = void;
};

template <class B>
concept byte = std::same_as<B, std::byte> || std::same_as<B, unsigned char> || std::same_as<B, char>;

template <class R>
concept range_of_bytes = std::ranges::contiguous_range<R> && byte<std::ranges::range_value_t<R>>;

/// The simple value undefined (RFC 8949, section 3.3). A destination of this type takes the item where a peer
/// sends undefined, and takes no other item; no other type takes undefined.
struct undefined_t {
    constexpr bool operator==(const undefined_t &) const = default;
};

/// The one value of `cbor::undefined_t`, as `std::nullopt` is the one value of `std::nullopt_t`.
inline constexpr undefined_t undefined{};

/// A tag that may be absent (QCBOR: OPTIONAL_TAG). The tag `number` is written before the item; the item is
/// read behind that tag and with no tag. `CBOR_DEFINE_TYPE`, `CBOR_DEFINE_TYPE_MEMBERS` and
/// `cbor::tagged_item` take it where they take a tag number. `cbor::schema` writes the tag and reads only an
/// item behind it.
struct optional_tag {
    std::uint64_t number;
    constexpr bool operator==(const optional_tag &) const = default;
};

/// No tag (QCBOR: NOT_A_TAG). Nothing is written before the item, and an item behind a tag is not read.
/// `CBOR_DEFINE_TYPE_MEMBERS` takes it where it takes a tag number: a class that lists its members is then a
/// map with no tag. `cbor::schema` does not take it.
struct untagged_t {
    constexpr bool operator==(const untagged_t &) const = default;
};

/// The one value of `cbor::untagged_t`.
inline constexpr untagged_t untagged{};

namespace detail
{
constexpr bool is_an_unassigned_simple_value(std::uint8_t number) noexcept
{
    return number < rfc8949::information_of_false ||
           number >= rfc8949::least_simple_value_in_a_following_byte;
}
struct fills_a_simple_value;
} // namespace detail

/// A simple value that RFC 8949, section 3.3, leaves unassigned: a number from 0 to 19 or from 32 to 255. The
/// numbers 20 to 23 are false, true, null and undefined, which `bool`, `std::nullptr_t` and
/// `cbor::undefined_t` take; 24 to 31 are reserved. The constructor throws `std::invalid_argument` for a
/// number from 20 to 31, so a constant of such a number does not compile; it takes a `std::uint8_t` and no
/// other type. A new `cbor::simple_value` holds 0. `cbor::structs` and `cbor::structs::at_path` read and
/// write it; `cbor::schema` does not take it, because its size depends on its number.
class simple_value
{
  public:
    constexpr simple_value() noexcept = default;
    constexpr explicit simple_value(std::same_as<std::uint8_t> auto number) : number_{number}
    {
        if (!detail::is_an_unassigned_simple_value(number)) [[unlikely]]
            detail::throw_invalid_argument("cbor: a simple value is a number from 0 to 19 or from 32 to 255");
    }
    constexpr std::uint8_t number() const noexcept { return number_; }
    constexpr bool operator==(const simple_value &) const = default;

  private:
    std::uint8_t number_ = 0;
    friend struct detail::fills_a_simple_value;
};

namespace detail
{

struct fills_a_simple_value {
    static constexpr void with(simple_value &destination, std::uint8_t number) noexcept
    {
        destination.number_ = number;
    }
};

using rfc8949::major_type;

inline constexpr std::uint64_t tag_of_self_described_cbor = 55799;
inline constexpr std::uint64_t tag_of_a_shareable = 28;
inline constexpr std::uint64_t tag_of_a_sharedref = 29;

constexpr bool is_a_tag_for_the_user(std::uint64_t number) noexcept
{
    constexpr auto taken = std::to_array<std::uint64_t>(
        {0, 1, 2, 3, 24, tag_of_a_shareable, tag_of_a_sharedref, 100, 258, 1001, 1002, 1004, 21334,
         tag_of_self_described_cbor, std::numeric_limits<std::uint16_t>::max(),
         std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint64_t>::max()});
    constexpr std::uint64_t first_of_the_typed_arrays = 64;
    constexpr std::uint64_t last_of_the_typed_arrays = 87;
    return !std::ranges::contains(taken, number) &&
           (number < first_of_the_typed_arrays || number > last_of_the_typed_arrays);
}

enum class tag_requirement : std::uint8_t { tag, optional_tag, not_a_tag };

struct tag_of_the_type {
    std::uint64_t number;
    tag_requirement requirement;
    constexpr bool operator==(const tag_of_the_type &) const = default;
};

template <class A>
concept kind_of_tag_argument = (std::integral<A> && !std::same_as<A, bool>) ||
                               std::same_as<A, cbor::optional_tag> || std::same_as<A, cbor::untagged_t>;

template <class A> constexpr bool is_a_tag_argument(const A &argument) noexcept
{
    if constexpr (std::same_as<A, cbor::optional_tag>)
        return is_a_tag_for_the_user(argument.number);
    else if constexpr (std::same_as<A, cbor::untagged_t>)
        return true;
    else if constexpr (kind_of_tag_argument<A>)
        return std::in_range<std::uint64_t>(argument) &&
               is_a_tag_for_the_user(static_cast<std::uint64_t>(argument));
    else
        return false;
}

template <class A> constexpr bool is_a_tag_of_an_item(const A &argument) noexcept
{
    return !std::same_as<A, cbor::untagged_t> && is_a_tag_argument(argument);
}

template <kind_of_tag_argument A> consteval tag_of_the_type tag_of(const A &argument) noexcept
{
    if constexpr (std::same_as<A, cbor::optional_tag>)
        return {argument.number, tag_requirement::optional_tag};
    else if constexpr (std::same_as<A, cbor::untagged_t>)
        return {0, tag_requirement::not_a_tag};
    else
        return {static_cast<std::uint64_t>(argument), tag_requirement::tag};
}

} // namespace detail

template <class T, detail::tag_of_the_type Tag>
    requires(Tag.requirement != detail::tag_requirement::not_a_tag &&
             detail::is_a_tag_for_the_user(Tag.number))
struct basic_tagged_item;

/// A tagged data item (RFC 8949, section 3.4): the content `T` and the tag `Tag`, in the order of
/// `std::array<T, N>`, for content that is no struct. `Tag` is a tag number or a `cbor::optional_tag`. A
/// struct names its tag itself. A negative number, a number that a type of the standard library owns, a
/// number that the registry of tags forbids and `cbor::untagged` do not compile. One number gives one type,
/// whatever the type of the integer that names it.
template <class T, auto Tag>
    requires(detail::is_a_tag_of_an_item(Tag))
using tagged_item = basic_tagged_item<T, detail::tag_of(Tag)>;

namespace detail
{

template <class T> inline constexpr bool is_a_tagged_item = false;
template <class T, tag_of_the_type Tag>
inline constexpr bool is_a_tagged_item<basic_tagged_item<T, Tag>> = true;

#if defined(__SIZEOF_INT128__)
__extension__ typedef __int128 signed_integer_of_128_bits;
__extension__ typedef unsigned __int128 unsigned_integer_of_128_bits;
template <class T>
concept integer_of_128_bits =
    std::same_as<T, signed_integer_of_128_bits> || std::same_as<T, unsigned_integer_of_128_bits>;
#else
template <class T>
concept integer_of_128_bits = false;
#endif

struct fills_a_bignum;
struct fills_a_data_item;
template <byte B>
constexpr std::weak_ordering order_of_the_items(std::span<const B> left, std::span<const B> right) noexcept;

} // namespace detail

/// One data item of any kind (RFC 8949, section 1.2), as it stands in the message: a pointer to its first
/// byte and its length. Nothing is copied. It is valid as long as the decoded bytes live and do not change. A
/// new `cbor::data_item` is empty, and only `decode` and `at_path` of `cbor::structs` fill it, with a
/// well-formed item and each of its tags. It is a range of bytes, so `decode`, `at_path`, `diagnose` and
/// `doc_end` take it as they take a message. A well-formed item can still hold a key twice or a text that is
/// not UTF-8. `encode` writes the bytes as they stand, so the item keeps the serialization that the peer gave
/// it; it throws `std::invalid_argument` for an empty `cbor::data_item` and for one whose bytes changed and
/// are no longer one well-formed item. A shared reference (tag 29) inside of it means another value in
/// another message. The elements of an array of any kind are a `std::vector` of it, and the pairs of a map
/// with keys of any kind are a `std::map` of it. Two of them are equal as two keys of a map are (RFC 8949,
/// section 5.6.1), whatever the serialization: an integer and a floating-point number are never equal, and
/// two maps are equal only where their pairs stand in the same order. `<` gives `std::map` an order for its
/// keys and says nothing about a greater number: items in the preferred serialization stand in the order of
/// section 4.2.1, but floating-point numbers stand in the order of their bits in double precision, where 0.0
/// and -0.0 are equal. A comparison needs `#include <cbor/structs.hpp>`. `cbor::schema` does not take it.
template <byte B> class CBOR_VIEW data_item : public std::ranges::view_interface<data_item<B>>
{
  public:
    constexpr data_item() noexcept = default;
    constexpr auto begin() const noexcept { return held.begin(); }
    constexpr auto end() const noexcept { return held.end(); }
    friend constexpr bool operator==(const data_item &a, const data_item &b) noexcept
    {
        return detail::order_of_the_items(a.held, b.held) == 0;
    }
    friend constexpr std::weak_ordering operator<=>(const data_item &a, const data_item &b) noexcept
    {
        return detail::order_of_the_items(a.held, b.held);
    }

  private:
    std::span<const B> held;
    friend struct detail::fills_a_data_item;
};

namespace detail
{

template <class T> inline constexpr bool is_the_data_item = false;
template <byte B> inline constexpr bool is_the_data_item<cbor::data_item<B>> = true;

struct fills_a_data_item {
    template <byte B>
    static constexpr void with(cbor::data_item<B> &destination, std::span<const B> bytes) noexcept
    {
        destination.held = bytes;
    }
};

} // namespace detail

#if defined(__SIZEOF_INT128__)
/// A number from 0 that fits 128 bits, as `cbor::bignum` holds it.
using unsigned_bignum = detail::unsigned_integer_of_128_bits;

/// A negative number that fits 128 bits, as `cbor::bignum` holds it.
using negative_bignum = detail::signed_integer_of_128_bits;

/// A bignum that fits no integer of 128 bits, with all that a library for larger integers needs (RFC 8949,
/// section 3.4.3). `bytes` views the unsigned integer n in network byte order as it stands in the decoded
/// bytes. Where `is_negative` is false the value is n; where it is true the value is -1 - n. As every view,
/// it is valid as long as the decoded bytes live and do not change.
struct bignum_content {
    bool is_negative = false;
    std::span<const std::byte> bytes;
    constexpr bool operator==(const bignum_content &other) const noexcept
    {
        return is_negative == other.is_negative && std::ranges::equal(bytes, other.bytes);
    }
};

/// A number of any size, as `decode` gives it. A new `cbor::bignum` is empty. `decode` takes a basic integer
/// and a bignum (RFC 8949, section 3.4.3) and fills `cbor::unsigned_bignum` for a value from 0 that fits 128
/// bits, `cbor::negative_bignum` for a negative value that fits, and `cbor::bignum_content` for every other
/// value. `value()` gives what it holds as a `std::variant`, to read with `std::holds_alternative`,
/// `std::get_if` and `std::visit`; `std::monostate` says that it is empty. Only `decode` fills it: a program
/// cannot set it, and `encode` does not take it. A program writes a large number through an integer of 128
/// bits.
class bignum
{
  public:
    using alternatives = std::variant<std::monostate, unsigned_bignum, negative_bignum, bignum_content>;
    constexpr bignum() noexcept = default;
    constexpr const alternatives &value() const & noexcept { return held; }
    void value() const && = delete;
    constexpr bool operator==(const bignum &) const = default;

  private:
    alternatives held;
    friend struct detail::fills_a_bignum;
};
#endif

} // namespace cbor

template <cbor::byte B> inline constexpr bool std::ranges::enable_borrowed_range<cbor::data_item<B>> = true;

#endif
