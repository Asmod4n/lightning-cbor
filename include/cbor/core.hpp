// The cursor over encoded bytes, and the read and the write of each data item (RFC 8949, sections 3, 3.1
// and 3.3).
// https://www.rfc-editor.org/rfc/rfc8949#section-3
#ifndef CBOR_CORE_HPP
#define CBOR_CORE_HPP

#include "error.hpp"
#include "rfc3629.hpp"
#include "rfc8949.hpp"

#include <algorithm>
#include <array>
#include <bit>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <limits>
#include <list>
#include <map>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#if defined(WITH_UTF8CHECKS)
#include <simdutf.h>
#if SIMDUTF_FEATURE_UTF16 || SIMDUTF_FEATURE_UTF32 || SIMDUTF_FEATURE_LATIN1 || SIMDUTF_FEATURE_BASE64 ||    \
    SIMDUTF_FEATURE_DETECT_ENCODING
#error "cbor: build simdutf with SIMDUTF_FEATURE_UTF8 as its only feature"
#endif
#endif

#if defined(__GNUC__) && !defined(__clang__)
#define CBOR_FLATTEN [[gnu::flatten]]
#define CBOR_ALWAYS_INLINE [[gnu::always_inline]]
#define CBOR_COLD [[gnu::cold]]
#else
#define CBOR_FLATTEN
#define CBOR_ALWAYS_INLINE
#define CBOR_COLD
#endif

#if defined(__clang__)
#define CBOR_VIEW [[gsl::Pointer]]
#else
#define CBOR_VIEW
#endif

#if defined(__clang__) && defined(__has_cpp_attribute) && __has_cpp_attribute(clang::lifetime_capture_by)
#define CBOR_CAPTURED_BY(value) [[clang::lifetime_capture_by(value)]]
#else
#define CBOR_CAPTURED_BY(value)
#endif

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
            throw std::invalid_argument("cbor: a simple value is a number from 0 to 19 or from 32 to 255");
    }
    constexpr std::uint8_t number() const noexcept { return number_; }
    constexpr bool operator==(const simple_value &) const = default;

  private:
    std::uint8_t number_ = 0;
};

namespace detail
{

using rfc8949::major_type;

inline constexpr std::uint64_t tag_of_self_described_cbor = 55799;

// The numbers that a struct, a class and a cbor::tagged_item do not take: the tags that a type of the
// standard library owns in this library or will own (0, 1, 2, 3, 24, 100, 258, 1001, 1002, 1004 and the typed
// arrays 64 to 87), the tags of shared values 28 and 29, tag 55799, which has no meaning for a value, and the
// numbers that the IANA registry calls always invalid.
constexpr bool is_a_tag_for_the_user(std::uint64_t number) noexcept
{
    constexpr std::array<std::uint64_t, 18> taken{0,
                                                  1,
                                                  2,
                                                  3,
                                                  24,
                                                  28,
                                                  29,
                                                  100,
                                                  258,
                                                  1001,
                                                  1002,
                                                  1004,
                                                  21334,
                                                  tag_of_self_described_cbor,
                                                  std::numeric_limits<std::uint16_t>::max(),
                                                  std::numeric_limits<std::uint32_t>::max(),
                                                  std::numeric_limits<std::uint64_t>::max(),
                                                  76};
    constexpr std::uint64_t first_of_the_typed_arrays = 64;
    constexpr std::uint64_t last_of_the_typed_arrays = 87;
    return !std::ranges::contains(taken, number) &&
           (number < first_of_the_typed_arrays || number > last_of_the_typed_arrays);
}

// The three requirements of a tag, in the words of QCBOR.
enum class tag_requirement : std::uint8_t { tag, optional_tag, not_a_tag };

struct tag_of_the_type {
    std::uint64_t number;
    tag_requirement requirement;
    constexpr bool operator==(const tag_of_the_type &) const = default;
};

template <class A>
concept kind_of_tag_argument = (std::integral<A> && !std::same_as<A, bool>) ||
                               std::same_as<A, cbor::optional_tag> || std::same_as<A, cbor::untagged_t>;

// The one check of a tag argument: a number of 0 or more that the user may take, an optional tag of such a
// number, or no tag.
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

// A cbor::tagged_item with no tag is its content alone, so it takes every tag argument but cbor::untagged.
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

} // namespace detail

#if defined(__SIZEOF_INT128__)
/// A number from 0 that fits 128 bits, as `cbor::bignum` holds it.
using unsigned_bignum = detail::unsigned_integer_of_128_bits;

/// A negative number that fits 128 bits, as `cbor::bignum` holds it.
using negative_bignum = detail::signed_integer_of_128_bits;

/// A bignum that fits no integer of 128 bits, with all that a library for larger integers needs (RFC 8949,
/// section 3.4.3). `bytes` views the unsigned integer n in network byte order as it stands in the decoded
/// bytes. Where `is_negative` is false the value is n; where it is true the value is -1 - n. As every view,
/// it is read only from bytes that outlive it: `cbor::owning` keeps the bytes with the value.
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

namespace detail
{

#if defined(__SIZEOF_INT128__)
template <class T>
concept is_the_bignum = std::same_as<T, bignum>;

struct fills_a_bignum {
    template <class Alternative> static constexpr void with(bignum &destination, const Alternative &value)
    {
        destination.held.template emplace<Alternative>(value);
    }
};
#else
template <class T>
concept is_the_bignum = false;
#endif

template <class T> inline constexpr bool is_a_big_integer_of_a_library = false;

template <class T>
concept big_integer_of_a_library = is_a_big_integer_of_a_library<T>;

template <class T>
concept unsigned_integer = std::unsigned_integral<T> && !integer_of_128_bits<T> && !std::same_as<T, bool> &&
                           !std::same_as<T, char> && !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> &&
                           !std::same_as<T, char16_t> && !std::same_as<T, char32_t>;

template <class T>
concept character = std::same_as<T, char8_t> || std::same_as<T, char16_t> || std::same_as<T, char32_t>;

template <class T> inline constexpr bool is_a_copied_text_string = false;
template <class Traits, class A>
inline constexpr bool is_a_copied_text_string<std::basic_string<char, Traits, A>> = true;

template <class Traits, class A>
inline constexpr bool is_a_copied_text_string<std::basic_string<char8_t, Traits, A>> = true;

// A text whose content the library checks to be UTF-8, at the read and at the write. A build with no
// WITH_UTF8CHECKS has no such text, and a std::u8string passes as a std::string does.
template <class T> inline constexpr bool is_a_checked_text_string = false;
#if defined(WITH_UTF8CHECKS)
template <class Traits, class A>
inline constexpr bool is_a_checked_text_string<std::basic_string<char8_t, Traits, A>> = true;
#endif

template <class T> inline constexpr bool is_a_copied_byte_string = false;
template <class A> inline constexpr bool is_a_copied_byte_string<std::vector<std::byte, A>> = true;

template <class T>
concept text_string = is_a_copied_text_string<T> || std::same_as<T, std::string_view>;

template <class T>
concept byte_string = is_a_copied_byte_string<T> || std::same_as<T, std::span<const std::byte>>;

template <class T>
concept string = text_string<T> || byte_string<T>;

template <class T>
concept signed_integer =
    std::signed_integral<T> && !integer_of_128_bits<T> && !std::same_as<T, char> && !std::same_as<T, wchar_t>;

template <class T>
concept boolean = std::same_as<T, bool>;

template <class T>
concept null = std::same_as<T, std::nullptr_t>;

template <class T>
concept undefined = std::same_as<T, undefined_t>;

template <class T>
concept simple = std::same_as<T, simple_value>;

template <class T>
concept floating_point = std::same_as<T, float> || std::same_as<T, double>;

template <class T>
concept scalar = unsigned_integer<T> || signed_integer<T> || boolean<T> || null<T> || undefined<T> ||
                 simple<T> || floating_point<T>;

template <class E>
concept element_of_a_typed_array = unsigned_integer<E> || signed_integer<E> || floating_point<E>
#if defined(__STDCPP_FLOAT16_T__)
                                   || std::same_as<E, std::float16_t>
#endif
    ;

// RFC 8746 section 2.1: the low eight bits of the tag are the fields 0b010, f, s, e and ll.
inline constexpr unsigned constant_bits_of_a_typed_array = 0b010U << 5U;
inline constexpr unsigned place_of_the_field_f = 4;
inline constexpr unsigned place_of_the_field_s = 3;
inline constexpr unsigned place_of_the_field_e = 2;

// The count of bits by which the count of bytes is shifted to give the count of elements: f + ll.
template <element_of_a_typed_array E>
inline constexpr unsigned shift_of_a_typed_array = unsigned{std::countr_zero(sizeof(E))};

template <element_of_a_typed_array E>
constexpr bool the_bytes_hold_whole_elements(std::uint64_t count_of_bytes) noexcept
{
    return count_of_bytes % sizeof(E) == 0;
}

// The library writes each element wider than one byte in little endian, on every host.
template <element_of_a_typed_array E> constexpr std::uint8_t tag_of_a_typed_array() noexcept
{
    const unsigned f = std::floating_point<E> ? 1 : 0;
    const unsigned s = std::signed_integral<E> ? 1 : 0;
    const unsigned e = sizeof(E) > 1 ? 1 : 0;
    const unsigned ll = shift_of_a_typed_array<E> - f;
    return static_cast<std::uint8_t>(constant_bits_of_a_typed_array | (f << place_of_the_field_f) |
                                     (s << place_of_the_field_s) | (e << place_of_the_field_e) | ll);
}

template <class E> struct bits_of : std::make_unsigned<E> {};
template <> struct bits_of<float> : std::type_identity<std::uint32_t> {};
template <> struct bits_of<double> : std::type_identity<std::uint64_t> {};
#if defined(__STDCPP_FLOAT16_T__)
template <> struct bits_of<std::float16_t> : std::type_identity<std::uint16_t> {};
#endif

template <element_of_a_typed_array E>
constexpr std::array<std::byte, sizeof(E)> little_endian_bytes_of(E value) noexcept
{
    using bits = typename bits_of<E>::type;
    bits native{};
    if constexpr (std::floating_point<E>)
        native = std::bit_cast<bits>(value);
    else
        native = static_cast<bits>(value);
    return std::bit_cast<std::array<std::byte, sizeof(E)>>(
        std::endian::native == std::endian::little ? native : std::byteswap(native));
}

template <element_of_a_typed_array E, byte B>
constexpr E from_little_endian(std::span<const B, sizeof(E)> bytes) noexcept
{
    using bits = typename bits_of<E>::type;
    std::array<B, sizeof(E)> copied{};
    std::ranges::copy(bytes, copied.begin());
    const bits loaded = std::bit_cast<bits>(copied);
    const bits native = std::endian::native == std::endian::little ? loaded : std::byteswap(loaded);
    if constexpr (std::floating_point<E>)
        return std::bit_cast<E>(native);
    else
        return static_cast<E>(native);
}

template <class T>
concept enumeration_with_a_fixed_underlying_type =
    std::is_enum_v<T> && requires { T{0}; } && !std::same_as<T, std::byte>;

template <class T>
concept enumeration =
    enumeration_with_a_fixed_underlying_type<T> &&
    (unsigned_integer<std::underlying_type_t<T>> || signed_integer<std::underlying_type_t<T>>);

// A type of the standard library that owns a tag: a point in time in whole seconds (tag 1, RFC 8949 section
// 3.4.2) and a calendar date (tag 100, RFC 8943).
template <class T>
concept tagged_standard_type =
    std::same_as<T, std::chrono::sys_seconds> || std::same_as<T, std::chrono::year_month_day>;

inline constexpr std::uint64_t tag_of_an_epoch_based_time = 1;
inline constexpr std::uint64_t tag_of_the_days_since_the_epoch = 100;
template <tagged_standard_type T>
inline constexpr std::uint64_t tag_of_the_standard_type =
    std::same_as<T, std::chrono::sys_seconds> ? tag_of_an_epoch_based_time : tag_of_the_days_since_the_epoch;

static_assert(std::numeric_limits<std::chrono::sys_seconds::rep>::digits >=
              std::numeric_limits<std::int64_t>::digits);

// The durations that an extended time and a duration of RFC 9581 hold in this library.
template <class D>
concept duration_of_rfc9581 =
    std::same_as<D, std::chrono::seconds> || std::same_as<D, std::chrono::milliseconds> ||
    std::same_as<D, std::chrono::microseconds> || std::same_as<D, std::chrono::nanoseconds>;
static_assert(std::numeric_limits<std::chrono::nanoseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits &&
              std::numeric_limits<std::chrono::microseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits &&
              std::numeric_limits<std::chrono::milliseconds::rep>::digits ==
                  std::numeric_limits<std::int64_t>::digits);

template <class T> inline constexpr bool is_an_extended_time = false;
template <duration_of_rfc9581 D>
    requires(!std::same_as<D, std::chrono::seconds>)
inline constexpr bool is_an_extended_time<std::chrono::sys_time<D>> = true;

// A point in time finer than a second (tag 1001, RFC 9581 section 3) and a duration (tag 1002, section 4).
template <class T>
concept extended_time_or_duration = is_an_extended_time<T> || duration_of_rfc9581<T>;

inline constexpr std::uint64_t tag_of_an_extended_time = 1001;
inline constexpr std::uint64_t tag_of_a_duration = 1002;
template <extended_time_or_duration T>
inline constexpr std::uint64_t tag_of_the_extended_type =
    is_an_extended_time<T> ? tag_of_an_extended_time : tag_of_a_duration;

template <class T> struct duration_of_the_extended_type : std::type_identity<T> {};
template <class D> struct duration_of_the_extended_type<std::chrono::sys_time<D>> : std::type_identity<D> {};

// The counts of days that a std::chrono::year_month_day holds.
inline constexpr std::int64_t least_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::min() / std::chrono::January / 1}.time_since_epoch().count();
inline constexpr std::int64_t greatest_days_of_a_date =
    std::chrono::sys_days{std::chrono::year::max() / std::chrono::December / 31}.time_since_epoch().count();
static_assert(std::in_range<std::int32_t>(least_days_of_a_date) &&
              std::in_range<std::int32_t>(greatest_days_of_a_date));
static_assert(std::in_range<std::chrono::days::rep>(least_days_of_a_date) &&
              std::in_range<std::chrono::days::rep>(greatest_days_of_a_date));

inline constexpr const char *date_is_not_valid =
    "cbor: a std::chrono::year_month_day is no date of the calendar";

// The count of days of a date that is ok lies inside an int32; the clamp gives the type its check.
template <std::size_t N>
constexpr bool no_two_numbers_are_equal(std::array<std::uint64_t, N> numbers) noexcept
{
    std::ranges::sort(numbers);
    return std::ranges::adjacent_find(numbers) == numbers.end();
}

constexpr bool the_days_give_a_date(std::int64_t days) noexcept
{
    return days >= least_days_of_a_date && days <= greatest_days_of_a_date;
}

constexpr std::int32_t saturating_days(std::int64_t days) noexcept
{
    return static_cast<std::int32_t>(std::clamp(days, least_days_of_a_date, greatest_days_of_a_date));
}

template <class T> inline constexpr bool is_a_vector = false;
template <class E, class A> inline constexpr bool is_a_vector<std::vector<E, A>> = true;

template <class T> inline constexpr bool is_a_deque_or_a_list = false;
template <class E, class A> inline constexpr bool is_a_deque_or_a_list<std::deque<E, A>> = true;
template <class E, class A> inline constexpr bool is_a_deque_or_a_list<std::list<E, A>> = true;

template <class T> inline constexpr bool is_a_std_array = false;
template <class E, std::size_t N> inline constexpr bool is_a_std_array<std::array<E, N>> = true;

template <class T> inline constexpr bool is_a_set = false;
template <class K, class C, class A> inline constexpr bool is_a_set<std::set<K, C, A>> = true;
template <class K, class H, class E, class A>
inline constexpr bool is_a_set<std::unordered_set<K, H, E, A>> = true;

template <class T> struct is_a_data_item;

template <class E>
concept item_that_is_no_number_and_no_byte =
    (!std::is_arithmetic_v<E> || integer_of_128_bits<E> || character<E>) && !std::same_as<E, std::byte> &&
    is_a_data_item<E>::value;

template <class T>
concept array = is_a_vector<T> && item_that_is_no_number_and_no_byte<std::ranges::range_value_t<T>>;

template <class T>
concept deque_or_list =
    is_a_deque_or_a_list<T> && item_that_is_no_number_and_no_byte<std::ranges::range_value_t<T>>;

template <class T>
concept std_array = is_a_std_array<T> && item_that_is_no_number_and_no_byte<std::ranges::range_value_t<T>>;

template <class T>
concept byte_string_of_fixed_size =
    is_a_std_array<T> && std::same_as<std::ranges::range_value_t<T>, std::byte>;

template <class T>
concept array_of_any_count = array<T> || deque_or_list<T>;

template <class T>
concept array_of_items = array_of_any_count<T> || std_array<T>;

template <class T> inline constexpr bool is_a_pair_or_a_tuple = false;
template <class First, class Second>
inline constexpr bool is_a_pair_or_a_tuple<std::pair<First, Second>> = true;
template <class... Ts> inline constexpr bool is_a_pair_or_a_tuple<std::tuple<Ts...>> = true;

// An element that is an object of its own: no reference, no const type, and not the type of std::ignore.
template <class E>
concept element_that_a_tuple_owns =
    std::same_as<E, std::remove_cvref_t<E>> && !std::same_as<E, std::remove_cvref_t<decltype(std::ignore)>>;

template <class T> inline constexpr bool owns_each_of_its_elements = false;
template <class First, class Second>
inline constexpr bool owns_each_of_its_elements<std::pair<First, Second>> =
    element_that_a_tuple_owns<First> && element_that_a_tuple_owns<Second>;
template <class... Ts>
inline constexpr bool owns_each_of_its_elements<std::tuple<Ts...>> = (element_that_a_tuple_owns<Ts> && ...);

template <class T> inline constexpr bool each_element_is_a_data_item = false;
template <class First, class Second>
inline constexpr bool each_element_is_a_data_item<std::pair<First, Second>> =
    is_a_data_item<First>::value && is_a_data_item<Second>::value;
template <class... Ts>
inline constexpr bool each_element_is_a_data_item<std::tuple<Ts...>> = (is_a_data_item<Ts>::value && ...);

template <class T> inline constexpr bool is_an_optional = false;
template <class T> inline constexpr bool is_an_optional<std::optional<T>> = true;

template <class T> inline constexpr bool is_an_item_or_null = false;
template <class V>
inline constexpr bool is_an_item_or_null<std::optional<V>> =
    element_that_a_tuple_owns<V> && !std::same_as<V, std::nullptr_t> && !is_an_optional<V> &&
    is_a_data_item<V>::value;

// A std::optional outside a struct: the item, or null where it is empty. A value type that is null itself, or
// that is a std::optional, would give null two meanings.
template <class T>
concept optional_item = is_an_optional<T> && is_an_item_or_null<T>;

// A std::pair or a std::tuple: an array of as many items as it has elements, each of its own type.
template <class T>
concept tuple_of_items =
    is_a_pair_or_a_tuple<T> && owns_each_of_its_elements<T> && each_element_is_a_data_item<T>;

inline constexpr std::uint64_t tag_of_a_set = 258;

template <class K>
inline constexpr bool a_map_takes_the_key =
    !floating_point<K> && !integer_of_128_bits<K> && !is_the_bignum<K> && !big_integer_of_a_library<K>;
template <class... Ts>
inline constexpr bool a_map_takes_the_key<std::variant<Ts...>> = (a_map_takes_the_key<Ts> && ...);

template <class K>
inline constexpr bool a_set_takes_the_key =
    !std::floating_point<K> && !std::same_as<K, bool> && !integer_of_128_bits<K> && !is_the_bignum<K> &&
    !big_integer_of_a_library<K> && !std::same_as<K, std::byte>;
template <class... Ts>
inline constexpr bool a_set_takes_the_key<std::variant<Ts...>> = (a_set_takes_the_key<Ts> && ...);

template <class T>
concept set =
    is_a_set<T> && a_set_takes_the_key<typename T::key_type> && is_a_data_item<typename T::key_type>::value;

template <class T>
concept map = a_map_takes_the_key<typename T::key_type> && requires(T &value, typename T::key_type key) {
    typename T::mapped_type;
    requires is_a_data_item<typename T::key_type>::value && is_a_data_item<typename T::mapped_type>::value;
    { value.try_emplace(std::move(key)).second } -> std::convertible_to<bool>;
    value.clear();
    value.size();
};

template <class T>
concept has_a_description = sizeof(cbor::describe_members<T>) != 0 &&
                            !requires { typename cbor::describe_members<T>::is_the_primary_template; };

// A description that lists the members of a struct as the elements of an array, in the listed order.
template <class T>
concept lists_its_elements = has_a_description<T> && requires { cbor::describe_members<T>::elements; };

template <class T>
concept lists_its_members =
    has_a_description<T> && (requires { cbor::describe_members<T>::pointers; } || lists_its_elements<T>);

// The checks of the tag that a description names, for a class and for an enumeration.
template <has_a_description T> consteval tag_of_the_type tag_of_the_description() noexcept
{
    static_assert(
        !requires { cbor::describe_members<T>::tag_number; },
        "cbor: a cbor::describe_members names its tag in the member tag, and has no member tag_number: "
        "static constexpr std::uint64_t tag{number};");
    constexpr bool names_a_tag = requires {
        requires kind_of_tag_argument<std::remove_const_t<decltype(cbor::describe_members<T>::tag)>>;
    };
    static_assert(names_a_tag,
                  "cbor: a cbor::describe_members names the tag number of the class: static constexpr "
                  "std::uint64_t tag{number}, cbor::optional_tag tag{number} or cbor::untagged_t tag{};");
    if constexpr (names_a_tag) {
        static_assert(
            is_a_tag_argument(cbor::describe_members<T>::tag),
            "cbor: this tag belongs to a type of the standard library, the registry forbids it, or it is "
            "negative");
        return tag_of(cbor::describe_members<T>::tag);
    } else {
        return {0, tag_requirement::not_a_tag};
    }
}

template <class T> consteval tag_of_the_type tag_of_the_enumeration() noexcept
{
    if constexpr (has_a_description<T>) {
        static_assert(
            !requires { cbor::describe_members<T>::pointers; } &&
                !requires { cbor::describe_members<T>::names; },
            "cbor: an enumeration has no members to list: CBOR_DEFINE_TYPE(type, tag) outside every "
            "namespace");
        return tag_of_the_description<T>();
    } else {
        return {0, tag_requirement::not_a_tag};
    }
}

// An enumeration that CBOR_DEFINE_TYPE gives a tag: the tag and then the integer of its underlying type.
template <class T>
concept enumeration_that_names_a_tag = enumeration<T> && has_a_description<T> &&
                                       tag_of_the_enumeration<T>().requirement != tag_requirement::not_a_tag;

// The types that CBOR_DEFINE_TYPE takes: an enumeration, and an aggregate that is no range and no tuple.
template <class T>
concept enumeration_or_aggregate =
    enumeration<T> || (std::is_class_v<T> && std::is_aggregate_v<T> && !std::ranges::range<T> &&
                       !requires { std::tuple_size<T>::value; } && !is_a_tagged_item<T> && !undefined<T>);

template <class T>
concept structure = std::is_class_v<T> && (has_a_description<T> || std::is_aggregate_v<T>) &&
                    !std::ranges::range<T> && !is_a_tagged_item<T> && !undefined<T>
#if defined(__SIZEOF_INT128__)
                    && !std::same_as<T, bignum_content>
#endif
    ;

template <class T>
concept container = array_of_items<T> || tuple_of_items<T> || set<T> || map<T> || structure<T>;

template <class T> inline constexpr bool is_a_tagged_data_item = false;
template <class T> inline constexpr bool is_a_variant_of_data_items = false;

template <class E>
concept number_of_a_typed_array = unsigned_integer<E> || signed_integer<E> || floating_point<E>;

template <class T>
concept vector_of_numbers = is_a_vector<T> && number_of_a_typed_array<std::ranges::range_value_t<T>>;

template <class T>
concept std_array_of_numbers = is_a_std_array<T> && number_of_a_typed_array<std::ranges::range_value_t<T>>;

template <class T>
concept deque_or_list_of_numbers =
    is_a_deque_or_a_list<T> && number_of_a_typed_array<std::ranges::range_value_t<T>>;

template <class T> inline constexpr bool is_a_span_of_const = false;
template <class E> inline constexpr bool is_a_span_of_const<std::span<const E>> = true;

template <class T>
concept span_of_numbers = is_a_span_of_const<T> && number_of_a_typed_array<typename T::value_type>;

template <class T>
concept span_of_items = is_a_span_of_const<T> && item_that_is_no_number_and_no_byte<typename T::value_type>;

template <class T>
concept span_that_is_written = span_of_numbers<T> || span_of_items<T>;

template <class T>
concept contiguous_numbers = vector_of_numbers<T> || std_array_of_numbers<T> || span_of_numbers<T>;

template <class T>
concept typed_array_that_is_read =
    vector_of_numbers<T> || std_array_of_numbers<T> || deque_or_list_of_numbers<T>;

template <class T>
concept data_item =
    scalar<T> || character<T> || string<T> || byte_string_of_fixed_size<T> || container<T> ||
    optional_item<T> || is_a_tagged_data_item<T> || is_a_variant_of_data_items<T> || enumeration<T> ||
    tagged_standard_type<T> || extended_time_or_duration<T> || typed_array_that_is_read<T> ||
    integer_of_128_bits<T> || is_the_bignum<T> || big_integer_of_a_library<T> || span_that_is_written<T>;

template <class T> struct is_a_data_item : std::bool_constant<data_item<T>> {};

} // namespace detail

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

template <class T, tag_of_the_type Tag>
inline constexpr bool is_a_tagged_data_item<basic_tagged_item<T, Tag>> = data_item<T>;

template <class T> inline constexpr bool is_a_variant = false;
template <class... Ts> inline constexpr bool is_a_variant<std::variant<Ts...>> = true;

template <class T> struct views_in : std::bool_constant<std::ranges::view<T>> {};
template <array_of_any_count T> struct views_in<T> : views_in<std::ranges::range_value_t<T>> {};
template <map T>
struct views_in<T>
    : std::bool_constant<views_in<typename T::key_type>::value || views_in<typename T::mapped_type>::value> {
};

#if defined(__SIZEOF_INT128__)
template <> struct views_in<bignum> : std::true_type {};
#endif
template <class E, std::size_t N> struct views_in<std::array<E, N>> : views_in<E> {};
template <class... Ts>
struct views_in<std::variant<Ts...>> : std::bool_constant<(views_in<Ts>::value || ...)> {};
template <class K, class C, class A> struct views_in<std::set<K, C, A>> : views_in<K> {};
template <class T, tag_of_the_type Tag> struct views_in<basic_tagged_item<T, Tag>> : views_in<T> {};
template <class K, class H, class E, class A>
struct views_in<std::unordered_set<K, H, E, A>> : views_in<K> {};
template <class First, class Second>
struct views_in<std::pair<First, Second>>
    : std::bool_constant<views_in<First>::value || views_in<Second>::value> {};
template <class... Ts>
struct views_in<std::tuple<Ts...>> : std::bool_constant<(views_in<Ts>::value || ...)> {};

template <class T> inline constexpr bool holds_a_view = views_in<T>::value;

template <string T>
inline constexpr major_type major_type_of =
    text_string<T> ? major_type::text_string : major_type::byte_string;

struct head {
    major_type major;
    std::uint8_t information;
    std::uint64_t argument;
};

template <unsigned_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer;
}
#if defined(__SIZEOF_INT128__)
inline constexpr std::uint64_t tag_of_an_unsigned_bignum = 2;
inline constexpr std::uint64_t tag_of_a_negative_bignum = 3;

// An integer of 128 bits takes a basic integer, which the preferred serialization writes for every value that
// fits 64 bits, and a bignum (RFC 8949, section 3.4.3). The unsigned type takes no negative value.
constexpr bool is_the_tag_of_a_bignum(const head &found) noexcept
{
    return found.major == major_type::tag &&
           (found.argument == tag_of_an_unsigned_bignum || found.argument == tag_of_a_negative_bignum);
}

template <class T>
    requires is_the_bignum<T> || big_integer_of_a_library<T>
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer ||
           is_the_tag_of_a_bignum(found);
}

template <integer_of_128_bits T> constexpr bool takes(const head &found) noexcept
{
    const bool holds_a_negative_value = std::same_as<T, signed_integer_of_128_bits>;
    if (found.major == major_type::unsigned_integer)
        return true;
    if (found.major == major_type::negative_integer)
        return holds_a_negative_value;
    return found.major == major_type::tag &&
           (found.argument == tag_of_an_unsigned_bignum ||
            (holds_a_negative_value && found.argument == tag_of_a_negative_bignum));
}
#endif
template <signed_integer T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::unsigned_integer || found.major == major_type::negative_integer;
}
template <string T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type_of<T>;
}
template <character T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::text_string;
}
template <boolean T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           (found.information == rfc8949::information_of_false ||
            found.information == rfc8949::information_of_true);
}
template <null T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float && found.information == rfc8949::information_of_null;
}
template <undefined T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information == rfc8949::information_of_undefined;
}
template <simple T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           (found.information < rfc8949::information_of_false ||
            (found.information == rfc8949::information_of_a_simple_value_in_a_following_byte &&
             found.argument >= rfc8949::least_simple_value_in_a_following_byte));
}
template <floating_point T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information >= rfc8949::information_of_half_precision &&
           found.information <= rfc8949::information_of_double_precision;
}
template <array_of_any_count T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array;
}
template <std_array T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array && found.argument == std::tuple_size_v<T>;
}
template <byte_string_of_fixed_size T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::byte_string && found.argument == std::tuple_size_v<T>;
}
template <tuple_of_items T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array && found.argument == std::tuple_size_v<T>;
}
template <optional_item T> constexpr bool takes(const head &found) noexcept
{
    return takes<std::nullptr_t>(found) || takes<typename T::value_type>(found);
}
template <set T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array ||
           (found.major == major_type::tag && found.argument == tag_of_a_set);
}
template <typed_array_that_is_read T> constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array || found.major == major_type::tag;
}
template <class T>
    requires map<T> || (structure<T> && !lists_its_elements<T>)
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::map;
}
template <class T>
    requires structure<T> && lists_its_elements<T>
constexpr bool takes(const head &found) noexcept
{
    return found.major == major_type::array &&
           found.argument ==
               std::tuple_size_v<std::remove_cvref_t<decltype(cbor::describe_members<T>::elements)>>;
}

struct binary_format {
    unsigned bits_of_exponent;
    unsigned bits_of_significand;
    constexpr std::uint64_t greatest_exponent() const noexcept
    {
        return (std::uint64_t{1} << bits_of_exponent) - 1;
    }
    constexpr std::uint64_t mask_of_significand() const noexcept
    {
        return (std::uint64_t{1} << bits_of_significand) - 1;
    }
    constexpr std::uint64_t bias() const noexcept { return greatest_exponent() >> 1; }
};
inline constexpr binary_format binary16{5, 10};
inline constexpr binary_format binary32{8, 23};
inline constexpr binary_format binary64{11, 52};

constexpr std::uint64_t bits_in_a_wider_format(std::uint64_t bits, binary_format from,
                                               binary_format to) noexcept
{
    const std::uint64_t sign = bits >> (from.bits_of_exponent + from.bits_of_significand);
    const std::uint64_t exponent = (bits >> from.bits_of_significand) & from.greatest_exponent();
    const std::uint64_t significand = bits & from.mask_of_significand();
    const unsigned more_bits_of_significand = to.bits_of_significand - from.bits_of_significand;
    const std::uint64_t wider_sign = sign << (to.bits_of_exponent + to.bits_of_significand);
    if (exponent == from.greatest_exponent())
        return wider_sign | (to.greatest_exponent() << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (exponent != 0)
        return wider_sign | ((exponent - from.bias() + to.bias()) << to.bits_of_significand) |
               (significand << more_bits_of_significand);
    if (significand == 0)
        return wider_sign;
    const auto bits_of_uint64 = unsigned{std::numeric_limits<std::uint64_t>::digits};
    const auto leading_zeros =
        static_cast<unsigned>(std::countl_zero(significand)) - (bits_of_uint64 - from.bits_of_significand);
    const std::uint64_t normalized = (significand << (leading_zeros + 1)) & from.mask_of_significand();
    return wider_sign | ((to.bias() - from.bias() - leading_zeros) << to.bits_of_significand) |
           (normalized << more_bits_of_significand);
}

template <byte B> constexpr std::uint8_t to_uint8(B from) noexcept
{
    return static_cast<std::uint8_t>(from);
}

#if defined(__clang__)
#pragma clang unsafe_buffer_usage begin
#endif
template <byte To, byte From> constexpr std::span<const To> view_as(std::span<const From> bytes) noexcept
{
    if constexpr (std::same_as<To, From>)
        return bytes;
    else
        return std::span<const To>{reinterpret_cast<const To *>(bytes.data()), bytes.size()};
}
#if defined(__clang__)
#pragma clang unsafe_buffer_usage end
#endif

[[noreturn]] inline void throw_invalid_argument(const char *what)
{
#if defined(__cpp_exceptions)
    throw std::invalid_argument{what};
#else
    std::ignore = what;
    std::terminate();
#endif
}

[[noreturn]] inline void throw_length_error(const char *what)
{
#if defined(__cpp_exceptions)
    throw std::length_error{what};
#else
    std::ignore = what;
    std::terminate();
#endif
}

inline constexpr const char *text_is_not_utf8 = "cbor: a text or a character is not UTF-8";
inline constexpr const char *variant_holds_no_value = "cbor: a std::variant holds no value";
inline constexpr const char *message_is_too_large =
    "cbor: the message holds more bytes than a std::uint32_t counts";

#if defined(__cpp_lib_saturation_arithmetic) && __cpp_lib_saturation_arithmetic >= 202603L
using std::saturating_add;
using std::saturating_cast;
using std::saturating_mul;
#else
template <std::unsigned_integral T> constexpr T saturating_add(T x, T y) noexcept
{
    T sum{};
    return __builtin_add_overflow(x, y, &sum) ? std::numeric_limits<T>::max() : sum;
}
template <std::unsigned_integral T> constexpr T saturating_mul(T x, T y) noexcept
{
    T product{};
    return __builtin_mul_overflow(x, y, &product) ? std::numeric_limits<T>::max() : product;
}
template <std::unsigned_integral To, std::unsigned_integral From>
constexpr To saturating_cast(From x) noexcept
{
    return std::in_range<To>(x) ? static_cast<To>(x) : std::numeric_limits<To>::max();
}
#endif

struct equal_bytes_fn {
    template <byte Left, byte Right> constexpr bool operator()(Left left, Right right) const noexcept
    {
        return to_uint8(left) == to_uint8(right);
    }
};
inline constexpr equal_bytes_fn equal_bytes{};

template <class To> struct cast_to_fn {
    template <class From> constexpr To operator()(From from) const noexcept { return static_cast<To>(from); }
};
template <class To> inline constexpr cast_to_fn<To> cast_to{};

template <class T> consteval std::size_t least_size_on_the_wire() noexcept;
template <class T>
    requires std::is_class_v<T>
consteval std::size_t least_size_of_a_structure() noexcept;

constexpr bool the_count_is_more_than_the_bytes_hold(std::uint64_t count, std::uint64_t least_bytes_of_one,
                                                     std::size_t bytes_left) noexcept
{
    return saturating_mul(count, least_bytes_of_one) > bytes_left;
}
constexpr bool the_room_is_less_than(std::size_t count, std::size_t capacity, std::size_t used) noexcept
{
    return capacity - used < count;
}

template <byte B> class cursor;
template <byte B> class front_and_rest;

template <byte B> class [[nodiscard]] CBOR_VIEW cursor
{
    std::span<const B> bytes{};
    constexpr explicit cursor(std::span<const B> rest) noexcept : bytes{rest} {}
    template <byte C> friend constexpr cursor<C> start_at(std::span<const C> encoded) noexcept;
    template <byte C> friend constexpr front_and_rest<C> split_at(cursor<C> at, std::uint64_t count) noexcept;

  public:
    constexpr cursor() noexcept = default;
    constexpr explicit operator bool() const noexcept { return bytes.data() != nullptr; }
    constexpr std::size_t remaining() const noexcept { return bytes.size(); }
    constexpr bool starts_with(std::uint8_t first) const noexcept
    {
        return !bytes.empty() && to_uint8(bytes.front()) == first;
    }
    constexpr bool reads_the_next_head(head &found) const noexcept
    {
        return bool{read_head(cursor{bytes}, found)};
    }
};

template <byte B> class CBOR_VIEW front_and_rest
{
    std::span<const B> first_bytes{};
    cursor<B> next{};

  public:
    constexpr front_and_rest() noexcept = default;
    constexpr front_and_rest(std::span<const B> first, cursor<B> after) noexcept
        : first_bytes{first}, next{after}
    {
    }
    constexpr std::span<const B> front() const noexcept { return first_bytes; }
    constexpr cursor<B> rest() const noexcept { return next; }
};

template <byte B> constexpr cursor<B> start_at(std::span<const B> encoded) noexcept
{
    return cursor<B>{encoded};
}

template <byte B> constexpr front_and_rest<B> split_at(cursor<B> at, std::uint64_t count) noexcept
{
    if (count > at.bytes.size() || !at) [[unlikely]]
        return {};
    const auto checked_count = static_cast<std::size_t>(count);
    return {at.bytes.first(checked_count), cursor<B>{at.bytes.subspan(checked_count)}};
}

constexpr std::size_t count_of_following_bytes(std::uint8_t additional_information) noexcept
{
    return std::size_t{1} << (additional_information - rfc8949::least_information_with_following_bytes);
}

constexpr bool is_a_reserved_two_byte_encoding_of_a_simple_value(const head &found) noexcept
{
    return found.major == major_type::simple_or_float &&
           found.information == rfc8949::information_of_a_simple_value_in_a_following_byte &&
           found.argument < rfc8949::least_simple_value_in_a_following_byte;
}

template <byte B> constexpr cursor<B> read_head(cursor<B> at, head &found) noexcept
{
    front_and_rest<B> initial = split_at(std::move(at), rfc8949::size_of_initial_byte);
    if (!initial.rest()) [[unlikely]]
        return {};
    const std::uint8_t initial_byte = to_uint8(initial.front().front());
    found.major =
        major_type{static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    found.information = static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    if (found.information < rfc8949::least_information_with_following_bytes) {
        found.argument = found.information;
        return initial.rest();
    }
    if (found.information > rfc8949::greatest_information_with_following_bytes) [[unlikely]]
        return {};
    front_and_rest<B> following = split_at(initial.rest(), count_of_following_bytes(found.information));
    if (!following.rest()) [[unlikely]]
        return {};
    std::uint64_t in_network_byte_order = 0;
    for (const B next : following.front())
        in_network_byte_order = (in_network_byte_order << rfc8949::bits_of_a_byte) | to_uint8(next);
    found.argument = in_network_byte_order;
    return following.rest();
}

template <byte B, unsigned_integer T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return {};
    value = static_cast<T>(found.argument);
    return next;
}

template <signed_integer T>
constexpr bool the_head_gives_the_signed_integer(const head &found, T &value) noexcept
{
    if (!takes<T>(found) || !std::in_range<T>(found.argument)) [[unlikely]]
        return false;
    value = found.major == major_type::negative_integer
                ? static_cast<T>(static_cast<std::int64_t>(~found.argument))
                : static_cast<T>(found.argument);
    return true;
}

template <byte B, signed_integer T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !the_head_gives_the_signed_integer(found, value)) [[unlikely]]
        return {};
    return next;
}

#if defined(__SIZEOF_INT128__)
inline constexpr std::size_t bytes_of_128_bits = sizeof(unsigned_integer_of_128_bits);
inline constexpr std::size_t bytes_of_64_bits = sizeof(std::uint64_t);
inline constexpr unsigned bits_of_64_bits = std::numeric_limits<std::uint64_t>::digits;

template <byte B>
constexpr unsigned_integer_of_128_bits
number_of_16_bytes_in_network_byte_order(std::span<const B, bytes_of_128_bits> bytes) noexcept
{
    const std::uint64_t upper =
        std::byteswap(from_little_endian<std::uint64_t, B>(bytes.template first<bytes_of_64_bits>()));
    const std::uint64_t lower =
        std::byteswap(from_little_endian<std::uint64_t, B>(bytes.template last<bytes_of_64_bits>()));
    return (unsigned_integer_of_128_bits{upper} << bits_of_64_bits) | lower;
}

// The number n that the content of a bignum holds. `from_the_content` starts at the content and ends where
// the input ends. Where 16 bytes stand there, they are loaded as one piece and the bytes behind the content
// are shifted out. A content of more than 16 bytes is a number of 128 bits only when the bytes before its
// last 16 are zero.
template <byte B>
constexpr bool the_content_of_the_bignum_gives_the_number(std::span<const B> content,
                                                          std::span<const B> from_the_content,
                                                          unsigned_integer_of_128_bits &number) noexcept
{
    if (content.size() > bytes_of_128_bits) [[unlikely]] {
        const std::span<const B> before_the_last_16 = content.first(content.size() - bytes_of_128_bits);
        if (!std::ranges::all_of(before_the_last_16, [](B one) { return to_uint8(one) == 0; })) [[unlikely]]
            return false;
        number = number_of_16_bytes_in_network_byte_order(content.template last<bytes_of_128_bits>());
        return true;
    }
    if (content.empty()) [[unlikely]] {
        number = 0;
        return true;
    }
    const unsigned bits_behind_the_content =
        static_cast<unsigned>(bytes_of_128_bits - content.size()) * rfc8949::bits_of_a_byte;
    if (from_the_content.size() >= bytes_of_128_bits) [[likely]] {
        number =
            number_of_16_bytes_in_network_byte_order(from_the_content.template first<bytes_of_128_bits>()) >>
            bits_behind_the_content;
        return true;
    }
    std::array<B, bytes_of_128_bits> at_the_end_of_16_bytes{};
    std::ranges::copy(content, std::span{at_the_end_of_16_bytes}.last(content.size()).begin());
    number = number_of_16_bytes_in_network_byte_order(
        std::span<const B, bytes_of_128_bits>{at_the_end_of_16_bytes});
    return true;
}

// The value of the number n with its sign: n, or -1 - n, which is the bitwise not of n. The signed type holds
// it when n is below 2^127.
template <integer_of_128_bits T>
constexpr bool the_number_and_its_sign_give_the_value(unsigned_integer_of_128_bits number, bool is_negative,
                                                      T &value) noexcept
{
    if constexpr (std::same_as<T, signed_integer_of_128_bits>) {
        constexpr unsigned_integer_of_128_bits two_to_the_power_127 =
            static_cast<unsigned_integer_of_128_bits>(1)
            << (std::numeric_limits<unsigned char>::digits * bytes_of_128_bits - 1);
        if (number >= two_to_the_power_127) [[unlikely]]
            return false;
        value = static_cast<T>(is_negative ? ~number : number);
        return true;
    } else {
        value = number;
        return !is_negative;
    }
}

template <byte B, integer_of_128_bits T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (found.major != major_type::tag) {
        if (!the_number_and_its_sign_give_the_value(
                found.argument, found.major == major_type::negative_integer, value)) [[unlikely]]
            return {};
        return next;
    }
    const bool is_negative = found.argument == tag_of_a_negative_bignum;
    head of_the_bytes{};
    next = read_head(std::move(next), of_the_bytes);
    if (!next || of_the_bytes.major != major_type::byte_string) [[unlikely]]
        return {};
    const std::size_t count_of_the_bytes_left = next.remaining();
    front_and_rest<B> all_that_is_left = split_at(std::move(next), count_of_the_bytes_left);
    front_and_rest<B> content = split_at(start_at(all_that_is_left.front()), of_the_bytes.argument);
    unsigned_integer_of_128_bits number = 0;
    if (!content.rest() ||
        !the_content_of_the_bignum_gives_the_number(content.front(), all_that_is_left.front(), number) ||
        !the_number_and_its_sign_give_the_value(number, is_negative, value)) [[unlikely]]
        return {};
    return content.rest();
}

// A basic integer and a bignum that fits fill an integer of 128 bits; every other bignum fills the content.
template <byte B> constexpr cursor<B> read(cursor<B> at, bignum &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<bignum>(found)) [[unlikely]]
        return {};
    if (found.major == major_type::unsigned_integer) {
        fills_a_bignum::with(value, unsigned_bignum{found.argument});
        return next;
    }
    if (found.major == major_type::negative_integer) {
        fills_a_bignum::with(value, static_cast<negative_bignum>(~unsigned_bignum{found.argument}));
        return next;
    }
    const bool is_negative = found.argument == tag_of_a_negative_bignum;
    head of_the_bytes{};
    next = read_head(std::move(next), of_the_bytes);
    if (!next || of_the_bytes.major != major_type::byte_string) [[unlikely]]
        return {};
    const std::size_t count_of_the_bytes_left = next.remaining();
    front_and_rest<B> all_that_is_left = split_at(std::move(next), count_of_the_bytes_left);
    front_and_rest<B> content = split_at(start_at(all_that_is_left.front()), of_the_bytes.argument);
    if (!content.rest()) [[unlikely]]
        return {};
    unsigned_bignum number = 0;
    if (the_content_of_the_bignum_gives_the_number(content.front(), all_that_is_left.front(), number))
        [[likely]] {
        negative_bignum negative = 0;
        if (!is_negative)
            fills_a_bignum::with(value, number);
        else if (the_number_and_its_sign_give_the_value(number, is_negative, negative))
            fills_a_bignum::with(value, negative);
        else
            fills_a_bignum::with(value, bignum_content{is_negative, view_as<std::byte>(content.front())});
        return content.rest();
    }
    fills_a_bignum::with(value, bignum_content{is_negative, view_as<std::byte>(content.front())});
    return content.rest();
}
#endif

template <byte B, enumeration T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    if constexpr (enumeration_that_names_a_tag<T>)
        at = read_the_tag(std::move(at), tag_of_the_enumeration<T>());
    std::underlying_type_t<T> number{};
    cursor<B> next = read(std::move(at), number);
    if (!next) [[unlikely]]
        return {};
    value = T{number};
    return next;
}

template <byte B, boolean T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = found.information == rfc8949::information_of_true;
    return next;
}

template <byte B, null T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = nullptr;
    return next;
}

template <byte B, undefined T> constexpr cursor<B> read(cursor<B> at, T &) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    return next;
}

template <byte B, simple T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    value = T{saturating_cast<std::uint8_t>(found.argument)};
    return next;
}

constexpr std::uint64_t bits_of_double_precision(const head &found) noexcept
{
    if (found.information == rfc8949::information_of_half_precision)
        return bits_in_a_wider_format(found.argument, binary16, binary64);
    if (found.information == rfc8949::information_of_single_precision)
        return bits_in_a_wider_format(found.argument, binary32, binary64);
    return found.argument;
}

constexpr bool is_a_nan(double value) noexcept
{
    return value != value;
}

constexpr bool narrow_with_no_loss(double wide, float &narrow) noexcept
{
    if (is_a_nan(wide)) {
        const std::uint64_t bits = std::bit_cast<std::uint64_t>(wide);
        const unsigned lost_bits = binary64.bits_of_significand - binary32.bits_of_significand;
        const std::uint64_t payload = bits & binary64.mask_of_significand();
        if ((payload & ((std::uint64_t{1} << lost_bits) - 1)) != 0)
            return false;
        const std::uint64_t sign = bits >> (binary64.bits_of_exponent + binary64.bits_of_significand);
        narrow = std::bit_cast<float>(static_cast<std::uint32_t>(
            (sign << (binary32.bits_of_exponent + binary32.bits_of_significand)) |
            (binary32.greatest_exponent() << binary32.bits_of_significand) | (payload >> lost_bits)));
        return true;
    }
    const bool is_infinite =
        wide == std::numeric_limits<double>::infinity() || wide == -std::numeric_limits<double>::infinity();
    const double greatest = std::numeric_limits<float>::max();
    if (!is_infinite && (wide > greatest || wide < -greatest))
        return false;
    narrow = static_cast<float>(wide);
    return double{narrow} == wide;
}

template <byte B, floating_point T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    const double wide = std::bit_cast<double>(bits_of_double_precision(found));
    if constexpr (std::same_as<T, double>) {
        value = wide;
    } else {
        if (!narrow_with_no_loss(wide, value)) [[unlikely]]
            return {};
    }
    return next;
}

// The whole seconds that a floating-point number holds: no fraction, and inside the range of std::int64_t.
constexpr bool the_float_gives_whole_seconds(double wide, std::int64_t &seconds) noexcept
{
    constexpr double two_to_the_63 = -static_cast<double>(std::numeric_limits<std::int64_t>::min());
    if (!(wide >= -two_to_the_63 && wide < two_to_the_63)) [[unlikely]]
        return false;
    seconds = static_cast<std::int64_t>(wide);
    return static_cast<double>(seconds) == wide;
}

// Reads the content of tag 1 (RFC 8949, section 3.4.2): an integer, or a floating-point number with no
// fraction.
template <byte B>
constexpr cursor<B> read_behind_the_tag(cursor<B> at, std::chrono::sys_seconds &value) noexcept
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    std::int64_t seconds{};
    if (takes<double>(found)) {
        if (!the_float_gives_whole_seconds(std::bit_cast<double>(bits_of_double_precision(found)), seconds))
            [[unlikely]]
            return {};
    } else if (!the_head_gives_the_signed_integer(found, seconds)) [[unlikely]] {
        return {};
    }
    value = std::chrono::sys_seconds{std::chrono::seconds{seconds}};
    return next;
}

// Reads the content of tag 100 (RFC 8943): the days since 1970-01-01, inside the dates that the type holds.
template <byte B>
constexpr cursor<B> read_behind_the_tag(cursor<B> at, std::chrono::year_month_day &value) noexcept
{
    std::int64_t days{};
    cursor<B> next = read(std::move(at), days);
    if (!next || !the_days_give_a_date(days)) [[unlikely]]
        return {};
    value = std::chrono::year_month_day{
        std::chrono::sys_days{std::chrono::days{static_cast<std::chrono::days::rep>(days)}}};
    return next;
}

template <byte B> constexpr cursor<B> read_the_tag_number(cursor<B> at, std::uint64_t number) noexcept;

template <byte B>
constexpr cursor<B> read_the_whole_seconds_of_an_extended_time(cursor<B> at,
                                                               std::chrono::sys_seconds &value) noexcept;

template <byte B, tagged_standard_type T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    at = read_head(std::move(at), found);
    if (found.major != major_type::tag) [[unlikely]]
        return {};
    if (found.argument == tag_of_the_standard_type<T>) [[likely]]
        return read_behind_the_tag(std::move(at), value);
    if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        if (found.argument == tag_of_an_extended_time)
            return read_the_whole_seconds_of_an_extended_time(std::move(at), value);
    }
    return {};
}

template <byte B, string T> constexpr void assign_string(T &value, std::span<const B> content)
{
    using element = std::ranges::range_value_t<T>;
    if constexpr (holds_a_view<T>) {
        value = T{view_as<element>(content)};
    } else if constexpr (std::same_as<element, B>) {
        value.assign(content.begin(), content.end());
    } else if constexpr (!byte<element>) {
        value.assign_range(content | std::views::transform(cast_to<element>));
    } else {
        if consteval {
            value.assign_range(content | std::views::transform(cast_to<element>));
        } else {
            const std::span<const element> same_bytes = view_as<element>(content);
            value.assign(same_bytes.begin(), same_bytes.end());
        }
    }
}

constexpr std::size_t count_of_octets_of(char32_t scalar_value) noexcept
{
    return std::size_t{1} + std::size_t{scalar_value > rfc3629::last_character_of_one_octet} +
           std::size_t{scalar_value > rfc3629::last_character_of_two_octets} +
           std::size_t{scalar_value > rfc3629::last_character_of_three_octets};
}

constexpr bool is_a_unicode_scalar_value(char32_t value) noexcept
{
    return value <= rfc3629::last_character_of_four_octets &&
           (value < rfc3629::first_surrogate || value > rfc3629::last_surrogate);
}

template <character T>
inline constexpr std::size_t most_octets_of_one =
    std::same_as<T, char8_t>    ? count_of_octets_of(rfc3629::last_character_of_one_octet)
    : std::same_as<T, char16_t> ? count_of_octets_of(rfc3629::last_character_of_three_octets)
                                : rfc3629::most_octets_of_a_character;

struct character_and_its_octets {
    char32_t scalar_value;
    std::size_t count_of_octets;
};

// The first character of `content` by the grammar of RFC 3629, section 4. A count of zero says that the
// content does not start with a character.
template <byte B> constexpr character_and_its_octets first_character_of(std::span<const B> content) noexcept
{
    if (content.empty()) [[unlikely]]
        return {};
    const std::uint8_t first = to_uint8(content.front());
    const std::size_t count = first < rfc3629::tail_octet             ? 1
                              : first < rfc3629::first_octet_of_two   ? 0
                              : first < rfc3629::first_octet_of_three ? 2
                              : first < rfc3629::first_octet_of_four  ? 3
                              : first < rfc3629::first_octet_of_none  ? 4
                                                                      : 0;
    if (count == 0 || count > content.size()) [[unlikely]]
        return {};
    const std::uint8_t bits_of_the_first_octet =
        count == 1 ? first
                   : static_cast<std::uint8_t>(first & (rfc3629::bits_of_a_tail_octet >> (count - 1)));
    char32_t scalar_value = bits_of_the_first_octet;
    for (const B octet : content.first(count).subspan(1)) {
        const std::uint8_t tail = to_uint8(octet);
        if ((tail & ~rfc3629::bits_of_a_tail_octet) != rfc3629::tail_octet) [[unlikely]]
            return {};
        scalar_value = (scalar_value << rfc3629::count_of_bits_of_a_tail_octet) |
                       static_cast<char32_t>(tail & rfc3629::bits_of_a_tail_octet);
    }
    if (!is_a_unicode_scalar_value(scalar_value) || count_of_octets_of(scalar_value) != count) [[unlikely]]
        return {};
    return {scalar_value, count};
}

template <byte B, character T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found) || found.argument > most_octets_of_one<T>) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest()) [[unlikely]]
        return {};
    const character_and_its_octets first = first_character_of(content.front());
    if (first.count_of_octets == 0 || first.count_of_octets != content.front().size()) [[unlikely]]
        return {};
    value = static_cast<T>(first.scalar_value);
    return content.rest();
}

#if defined(WITH_UTF8CHECKS)
template <class R> constexpr bool is_valid_utf8(const R &content) noexcept
{
    return simdutf::validate_utf8(content);
}
#endif

template <byte B, string T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found)) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest()) [[unlikely]]
        return {};
#if defined(WITH_UTF8CHECKS)
    if constexpr (is_a_checked_text_string<T>) {
        if (!is_valid_utf8(content.front())) [[unlikely]]
            return {};
    }
#endif
    assign_string(value, content.front());
    return content.rest();
}

template <byte B, byte_string_of_fixed_size T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    head found{};
    cursor<B> after_the_head = read_head(std::move(at), found);
    if (!after_the_head || !takes<T>(found)) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), found.argument);
    if (!content.rest()) [[unlikely]]
        return {};
    if consteval {
        std::ranges::transform(content.front().template first<std::tuple_size_v<T>>(), value.begin(),
                               cast_to<std::byte>);
    } else {
        std::ranges::copy(view_as<std::byte>(content.front()).template first<std::tuple_size_v<T>>(),
                          value.begin());
    }
    return content.rest();
}

template <std::size_t Size, std::ranges::viewable_range R> constexpr auto chunk(R &&whole)
{
    using difference = std::ranges::range_difference_t<R>;
    static_assert(Size > 0 && std::in_range<difference>(Size));
    auto all = std::views::all(std::forward<R>(whole));
    return std::views::iota(std::size_t{0}, std::ranges::size(std::views::stride(all, difference{Size}))) |
           std::views::transform(
               [all](std::size_t i) { return all | std::views::drop(i * Size) | std::views::take(Size); });
}

// Fills each element from its bytes in little endian. `content` holds at least as many bytes as the elements
// take.
template <std::ranges::range R, byte B>
constexpr void fill_each_element_from_little_endian(std::span<const B> content, R &elements) noexcept
{
    using E = std::ranges::range_value_t<R>;
    for (auto [element, bytes] : std::views::zip(elements, chunk<sizeof(E)>(content)))
        element = from_little_endian<E>(std::span<const B>{bytes}.template first<sizeof(E)>());
}

template <class S, std::ranges::range R>
constexpr void put_each_element_in_little_endian(S &sink, const R &elements)
{
    for (const std::ranges::range_value_t<R> element : elements)
        sink.put(little_endian_bytes_of(element));
}

// Fills `elements` from the first bytes of `content`, which holds at least as many bytes as the elements
// take.
template <element_of_a_typed_array E, byte B>
constexpr void copy_the_elements_from(std::span<const B> content, std::span<E> elements) noexcept
{
    const auto one_by_one = [&] { fill_each_element_from_little_endian(content, elements); };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            std::ranges::copy(view_as<std::byte>(content.first(elements.size_bytes())),
                              std::as_writable_bytes(elements).begin());
        else
            one_by_one();
    }
}

template <class S, element_of_a_typed_array E>
constexpr void put_the_elements(S &sink, std::span<const E> elements)
{
    const auto one_by_one = [&] { put_each_element_in_little_endian(sink, elements); };
    if consteval {
        one_by_one();
    } else {
        if constexpr (std::endian::native == std::endian::little)
            sink.put(std::as_bytes(elements));
        else
            one_by_one();
    }
}

inline constexpr std::uint8_t tag_of_a_clamped_uint8_array = 68;

template <number_of_a_typed_array E> constexpr std::uint8_t tag_of_a_big_endian_typed_array() noexcept
{
    return static_cast<std::uint8_t>(tag_of_a_typed_array<E>() & ~(1U << place_of_the_field_e));
}

template <number_of_a_typed_array E, byte B>
constexpr E from_big_endian(std::span<const B, sizeof(E)> bytes) noexcept
{
    std::array<B, sizeof(E)> reversed{};
    std::ranges::reverse_copy(bytes, reversed.begin());
    return from_little_endian<E>(std::span<const B, sizeof(E)>{reversed});
}

enum class order_of_a_typed_array : std::uint8_t { none, little_endian, big_endian };

template <number_of_a_typed_array E>
constexpr order_of_a_typed_array order_that_the_tag_states(std::uint64_t tag) noexcept
{
    if (tag == tag_of_a_typed_array<E>() ||
        (std::same_as<E, std::uint8_t> && tag == tag_of_a_clamped_uint8_array))
        return order_of_a_typed_array::little_endian;
    if (sizeof(E) > 1 && tag == tag_of_a_big_endian_typed_array<E>())
        return order_of_a_typed_array::big_endian;
    return order_of_a_typed_array::none;
}

template <byte B, vector_of_numbers T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    using E = std::ranges::range_value_t<T>;
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (found.major == major_type::array) {
        if (the_count_is_more_than_the_bytes_hold(found.argument, rfc8949::size_of_initial_byte,
                                                  next.remaining())) [[unlikely]]
            return {};
        value.resize(static_cast<std::size_t>(found.argument));
        for (E &element : value) {
            next = read(std::move(next), element);
            if (!next) [[unlikely]]
                return {};
        }
        return next;
    }
    if (found.major != major_type::tag) [[unlikely]]
        return {};
    const order_of_a_typed_array order = order_that_the_tag_states<E>(found.argument);
    head of_the_bytes{};
    cursor<B> after_the_head = read_head(std::move(next), of_the_bytes);
    if (order == order_of_a_typed_array::none || !after_the_head ||
        of_the_bytes.major != major_type::byte_string) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), of_the_bytes.argument);
    if (!content.rest() || !the_bytes_hold_whole_elements<E>(content.front().size())) [[unlikely]]
        return {};
    value.resize(content.front().size() / sizeof(E));
    if (order == order_of_a_typed_array::little_endian) [[likely]] {
        copy_the_elements_from(content.front(), std::span<E>{value});
    } else {
        for (auto [element, bytes] : std::views::zip(value, chunk<sizeof(E)>(content.front())))
            element = from_big_endian<E>(std::span<const B>{bytes}.template first<sizeof(E)>());
    }
    return content.rest();
}

template <number_of_a_typed_array E, byte B>
constexpr front_and_rest<B> split_at_the_elements_that_the_tag_states(cursor<B> after_the_tag,
                                                                      order_of_a_typed_array order)
{
    head of_the_bytes{};
    cursor<B> after_the_head = read_head(std::move(after_the_tag), of_the_bytes);
    if (order == order_of_a_typed_array::none || !after_the_head ||
        of_the_bytes.major != major_type::byte_string) [[unlikely]]
        return {};
    front_and_rest<B> content = split_at(std::move(after_the_head), of_the_bytes.argument);
    if (!content.rest() || !the_bytes_hold_whole_elements<E>(content.front().size())) [[unlikely]]
        return {};
    return content;
}

template <number_of_a_typed_array E, byte B>
constexpr E element_in_the_order(order_of_a_typed_array order, std::span<const B, sizeof(E)> bytes) noexcept
{
    return order == order_of_a_typed_array::little_endian ? from_little_endian<E>(bytes)
                                                          : from_big_endian<E>(bytes);
}

template <byte B, std_array_of_numbers T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    using E = std::ranges::range_value_t<T>;
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (found.major == major_type::array) {
        if (found.argument != value.size()) [[unlikely]]
            return {};
        for (E &element : value) {
            next = read(std::move(next), element);
            if (!next) [[unlikely]]
                return {};
        }
        return next;
    }
    if (found.major != major_type::tag) [[unlikely]]
        return {};
    const order_of_a_typed_array order = order_that_the_tag_states<E>(found.argument);
    front_and_rest<B> content = split_at_the_elements_that_the_tag_states<E>(std::move(next), order);
    if (!content.rest() || content.front().size() != std::span<const E>{value}.size_bytes()) [[unlikely]]
        return {};
    if (order == order_of_a_typed_array::little_endian) [[likely]] {
        copy_the_elements_from(content.front(), std::span<E>{value});
    } else {
        for (auto [element, bytes] : std::views::zip(value, chunk<sizeof(E)>(content.front())))
            element = from_big_endian<E>(std::span<const B>{bytes}.template first<sizeof(E)>());
    }
    return content.rest();
}

template <byte B, deque_or_list_of_numbers T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    using E = std::ranges::range_value_t<T>;
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (found.major == major_type::array) {
        if (the_count_is_more_than_the_bytes_hold(found.argument, rfc8949::size_of_initial_byte,
                                                  next.remaining())) [[unlikely]]
            return {};
        value.clear();
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            next = read(std::move(next), value.emplace_back());
            if (!next) [[unlikely]]
                return {};
        }
        return next;
    }
    if (found.major != major_type::tag) [[unlikely]]
        return {};
    const order_of_a_typed_array order = order_that_the_tag_states<E>(found.argument);
    front_and_rest<B> content = split_at_the_elements_that_the_tag_states<E>(std::move(next), order);
    if (!content.rest()) [[unlikely]]
        return {};
    value.clear();
    for (auto bytes : chunk<sizeof(E)>(content.front()))
        value.push_back(
            element_in_the_order<E, B>(order, std::span<const B>{bytes}.template first<sizeof(E)>()));
    return content.rest();
}

template <byte B, span_that_is_written T> constexpr cursor<B> read(cursor<B>, T &)
{
    static_assert(
        false, "cbor: a std::span of elements is written and is not read: the bytes of a typed array are not "
               "aligned and an array of items has no storage; read into a std::vector");
    return {};
}

template <byte B, array T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(
            found.argument, least_size_on_the_wire<std::ranges::range_value_t<T>>(), next.remaining()))
        [[unlikely]]
        return {};
    value.resize(static_cast<std::size_t>(found.argument));
    for (auto &element : value) {
        next = read(std::move(next), element);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, deque_or_list T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(
            found.argument, least_size_on_the_wire<std::ranges::range_value_t<T>>(), next.remaining()))
        [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
        next = read(std::move(next), value.emplace_back());
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, std_array T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    for (auto &element : value) {
        next = read(std::move(next), element);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

inline constexpr std::uint8_t initial_byte_of_null = static_cast<std::uint8_t>(
    (std::to_underlying(major_type::simple_or_float) << rfc8949::bits_of_additional_information) |
    rfc8949::information_of_null);

template <byte B, optional_item T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    if (at.starts_with(initial_byte_of_null)) {
        value.reset();
        std::nullptr_t null{};
        return read(std::move(at), null);
    }
    return read(std::move(at), value.emplace());
}

template <byte B, tuple_of_items T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        std::ignore = ((next = read(std::move(next), std::get<I>(value)), bool{next}) && ...);
    }(std::make_index_sequence<std::tuple_size_v<T>>{});
    return next;
}

template <byte B> constexpr cursor<B> read_the_head_of_the_array_of_a_set(cursor<B> at, head &found)
{
    cursor<B> next = read_head(std::move(at), found);
    if (next && found.major == major_type::tag) {
        if (found.argument != tag_of_a_set) [[unlikely]]
            return {};
        next = read_head(std::move(next), found);
    }
    if (!next || found.major != major_type::array) [[unlikely]]
        return {};
    return next;
}

template <byte B, set T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_the_head_of_the_array_of_a_set(std::move(at), found);
    if (!next) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(found.argument, least_size_on_the_wire<typename T::key_type>(),
                                              next.remaining())) [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
        typename T::key_type key{};
        next = read(std::move(next), key);
        if (!next) [[unlikely]]
            return {};
        if (!value.insert(std::move(key)).second) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B, map T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    head found{};
    cursor<B> next = read_head(std::move(at), found);
    if (!next || !takes<T>(found)) [[unlikely]]
        return {};
    if (the_count_is_more_than_the_bytes_hold(found.argument,
                                              least_size_on_the_wire<typename T::key_type>() +
                                                  least_size_on_the_wire<typename T::mapped_type>(),
                                              next.remaining())) [[unlikely]]
        return {};
    value.clear();
    for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
        typename T::key_type key{};
        next = read(std::move(next), key);
        if (!next) [[unlikely]]
            return {};
        const auto [place, inserted] = value.try_emplace(std::move(key));
        if (!inserted) [[unlikely]]
            return {};
        next = read(std::move(next), place->second);
        if (!next) [[unlikely]]
            return {};
    }
    return next;
}

template <byte B>
[[gnu::cold]] constexpr decode_result find_the_error_of_the_head(std::span<const B> encoded) noexcept;

struct no_report {
    static constexpr bool is_wanted = false;
    constexpr void operator()(errc, std::size_t) const noexcept {}
};

struct report_of_the_error {
    static constexpr bool is_wanted = true;
    decode_result found{0, errc{}};
    constexpr void operator()(errc ec, std::size_t offset) noexcept { found = {offset, ec}; }
};

template <class Report>
constexpr bool the_key_is_new_or_report(bool is_new, std::size_t place_of_the_key, Report &report) noexcept
{
    if (!is_new) [[unlikely]]
        report(errc::duplicate_key, place_of_the_key);
    return is_new;
}

template <byte B, class Report>
constexpr front_and_rest<B> split_at_or_report_the_end(cursor<B> at, std::uint64_t count,
                                                       std::span<const B> encoded, Report &report) noexcept
{
    front_and_rest<B> parts = split_at(std::move(at), count);
    if (!parts.rest()) [[unlikely]]
        report(errc::unexpected_end, encoded.size());
    return parts;
}

template <byte B, class Report>
constexpr front_and_rest<B>
split_at_the_items_or_report_the_end(cursor<B> at, std::uint64_t count, std::uint64_t size_of_one,
                                     std::span<const B> encoded, Report &report) noexcept
{
    return split_at_or_report_the_end(std::move(at), saturating_mul(count, size_of_one), encoded, report);
}

template <byte B, class Report>
constexpr cursor<B> read_head_or_report(cursor<B> at, head &found, std::span<const B> encoded,
                                        Report &report) noexcept
{
    if constexpr (Report::is_wanted) {
        const std::size_t place = encoded.size() - at.remaining();
        cursor<B> next = read_head(std::move(at), found);
        if (!next) {
            const decode_result of_the_head = find_the_error_of_the_head(encoded.subspan(place));
            report(of_the_head.ec, of_the_head.offset + place);
        }
        return next;
    } else {
        return read_head(std::move(at), found);
    }
}

template <byte B, class Report>
[[gnu::cold, gnu::noinline]] constexpr cursor<B>
report_a_reserved_two_byte_encoding_of_a_simple_value(std::size_t place_of_the_head, Report &report) noexcept
{
    report(errc::not_well_formed, place_of_the_head);
    return {};
}

template <byte B, class Report>
constexpr cursor<B> skip_data_items(cursor<B> at, std::uint64_t pending, std::span<const B> encoded,
                                    Report &report) noexcept
{
    while (pending != 0) {
        head found{};
        const std::size_t place_of_the_head = encoded.size() - at.remaining();
        at = read_head_or_report(std::move(at), found, encoded, report);
        if (!at) [[unlikely]]
            return {};
        --pending;
        if (found.major == major_type::byte_string || found.major == major_type::text_string) {
            at = split_at(std::move(at), found.argument).rest();
        } else if (found.major == major_type::array || found.major == major_type::map) {
            const std::uint64_t items_of_one = found.major == major_type::map ? 2 : 1;
            if (the_count_is_more_than_the_bytes_hold(found.argument, rfc8949::size_of_initial_byte,
                                                      at.remaining())) [[unlikely]] {
                if constexpr (!Report::is_wanted)
                    return {};
                pending = at.remaining() + 1;
            } else {
                pending += found.argument * items_of_one;
            }
        } else if (found.major == major_type::tag) {
            ++pending;
        } else if (is_a_reserved_two_byte_encoding_of_a_simple_value(found)) [[unlikely]] {
            return report_a_reserved_two_byte_encoding_of_a_simple_value<B>(place_of_the_head, report);
        }
        if (!at) [[unlikely]] {
            report(errc::unexpected_end, encoded.size());
            return {};
        }
        if (the_count_is_more_than_the_bytes_hold(pending, rfc8949::size_of_initial_byte, at.remaining()))
            [[unlikely]] {
            if constexpr (!Report::is_wanted)
                return {};
            pending = at.remaining() + 1;
        }
    }
    return at;
}

template <byte B, class Report>
[[gnu::noinline]] constexpr cursor<B> skip_the_rest_of_the_item(cursor<B> at, const head &found,
                                                                std::span<const B> encoded,
                                                                Report &report) noexcept
{
    std::uint64_t pending = 0;
    if (found.major == major_type::byte_string || found.major == major_type::text_string)
        at = split_at(std::move(at), found.argument).rest();
    else if (found.major == major_type::array)
        pending = found.argument;
    else if (found.major == major_type::map)
        pending = the_count_is_more_than_the_bytes_hold(found.argument, rfc8949::size_of_initial_byte,
                                                        at.remaining())
                      ? at.remaining() + 1
                      : found.argument + found.argument;
    else if (found.major == major_type::tag)
        pending = 1;
    else if (is_a_reserved_two_byte_encoding_of_a_simple_value(found)) [[unlikely]] {
        const std::size_t size_of_the_head = rfc8949::size_of_initial_byte + sizeof(std::uint8_t);
        return report_a_reserved_two_byte_encoding_of_a_simple_value<B>(
            encoded.size() - at.remaining() - size_of_the_head, report);
    }
    if (!at) [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    if (the_count_is_more_than_the_bytes_hold(pending, rfc8949::size_of_initial_byte, at.remaining()))
        [[unlikely]] {
        if constexpr (!Report::is_wanted)
            return {};
        pending = at.remaining() + 1;
    }
    return skip_data_items(std::move(at), pending, encoded, report);
}

// The keys of the map of an extended time (RFC 9581, sections 3.1, 3.3 and 3.4). A negative key -n has the
// argument n - 1 on the wire.
inline constexpr std::uint64_t key_of_the_base_time = 1;
inline constexpr std::uint64_t key_of_the_critical_timescale = 13;
inline constexpr std::uint64_t argument_of_the_key_of_the_timescale = 0;
inline constexpr std::uint64_t argument_of_the_second_key_of_the_timescale = 12;
inline constexpr std::uint64_t timescale_of_utc = 0;
inline constexpr unsigned digits_of_a_step_of_the_fraction_keys = 3;
inline constexpr unsigned digits_of_the_finest_fraction_key = 18;
inline constexpr std::uint64_t least_bytes_of_a_pair = 2;

constexpr std::uint64_t ten_to_the(unsigned digits) noexcept
{
    constexpr std::uint64_t ten = 10;
    std::uint64_t power = 1;
    for (unsigned i = 0; i < digits; ++i)
        power *= ten;
    return power;
}

// What the map of an extended time gave: the whole seconds of key 1, and the fraction of one of the keys -3
// to -18 with the count of decimal digits of that key; zero digits where no such key stood.
struct parts_of_an_extended_time {
    std::int64_t seconds = 0;
    std::uint64_t fraction = 0;
    unsigned digits_of_the_fraction = 0;
};

// Reads the map of tag 1001 or 1002. An unsigned key that is not implemented is an error, and every other
// negative key and every text key is passed with its value (RFC 9581, section 3).
template <byte B, class Report>
constexpr cursor<B> read_the_map_of_an_extended_time(cursor<B> at, parts_of_an_extended_time &parts,
                                                     std::span<const B> encoded, Report &report) noexcept
{
    const std::size_t place_of_the_map = encoded.size() - at.remaining();
    head map{};
    at = read_head_or_report(std::move(at), map, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (map.major != major_type::map) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    if (the_count_is_more_than_the_bytes_hold(map.argument, least_bytes_of_a_pair, at.remaining()))
        [[unlikely]] {
        report(errc::unexpected_end, encoded.size());
        return {};
    }
    bool has_a_base_time = false;
    bool the_base_time_is_a_float = false;
    bool has_a_timescale = false;
    for (std::uint64_t pair = 0; pair < map.argument; ++pair) {
        const std::size_t place_of_the_key = encoded.size() - at.remaining();
        head key{};
        at = read_head_or_report(std::move(at), key, encoded, report);
        if (!at) [[unlikely]]
            return {};
        const bool is_a_fraction = key.major == major_type::negative_integer &&
                                   key.argument < digits_of_the_finest_fraction_key &&
                                   (key.argument + 1) % digits_of_a_step_of_the_fraction_keys == 0;
        const bool is_a_timescale =
            (key.major == major_type::unsigned_integer && key.argument == key_of_the_critical_timescale) ||
            (key.major == major_type::negative_integer &&
             (key.argument == argument_of_the_key_of_the_timescale ||
              key.argument == argument_of_the_second_key_of_the_timescale));
        if (key.major == major_type::unsigned_integer && key.argument == key_of_the_base_time) [[likely]] {
            if (!the_key_is_new_or_report(!has_a_base_time, place_of_the_key, report)) [[unlikely]]
                return {};
            has_a_base_time = true;
            const std::size_t place_of_the_value = encoded.size() - at.remaining();
            head value{};
            at = read_head_or_report(std::move(at), value, encoded, report);
            if (!at) [[unlikely]]
                return {};
            if (takes<double>(value)) {
                the_base_time_is_a_float = true;
                if (!the_float_gives_whole_seconds(std::bit_cast<double>(bits_of_double_precision(value)),
                                                   parts.seconds)) [[unlikely]] {
                    report(errc::result_out_of_range, place_of_the_value);
                    return {};
                }
            } else if (!the_head_gives_the_signed_integer(value, parts.seconds)) [[unlikely]] {
                report(takes<std::int64_t>(value) ? errc::result_out_of_range : errc::incorrect_type,
                       place_of_the_value);
                return {};
            }
        } else if (is_a_fraction) {
            if (!the_key_is_new_or_report(parts.digits_of_the_fraction == 0, place_of_the_key, report))
                [[unlikely]]
                return {};
            const std::size_t place_of_the_value = encoded.size() - at.remaining();
            head value{};
            at = read_head_or_report(std::move(at), value, encoded, report);
            if (!at) [[unlikely]]
                return {};
            if (value.major != major_type::unsigned_integer) [[unlikely]] {
                report(errc::incorrect_type, place_of_the_value);
                return {};
            }
            parts.fraction = value.argument;
            parts.digits_of_the_fraction = static_cast<unsigned>(key.argument) + 1;
        } else if (is_a_timescale) {
            if (!the_key_is_new_or_report(!has_a_timescale, place_of_the_key, report)) [[unlikely]]
                return {};
            has_a_timescale = true;
            const std::size_t place_of_the_value = encoded.size() - at.remaining();
            head value{};
            at = read_head_or_report(std::move(at), value, encoded, report);
            if (!at) [[unlikely]]
                return {};
            if (value.major != major_type::unsigned_integer || value.argument != timescale_of_utc)
                [[unlikely]] {
                report(value.major == major_type::unsigned_integer ? errc::result_out_of_range
                                                                   : errc::incorrect_type,
                       place_of_the_value);
                return {};
            }
        } else if (key.major == major_type::negative_integer || key.major == major_type::text_string) {
            at = skip_the_rest_of_the_item(std::move(at), key, encoded, report);
            if (!at) [[unlikely]]
                return {};
            at = skip_data_items(std::move(at), 1, encoded, report);
            if (!at) [[unlikely]]
                return {};
        } else {
            report(errc::incorrect_type, place_of_the_key);
            return {};
        }
    }
    if (!has_a_base_time) [[unlikely]] {
        report(errc::key_not_found, place_of_the_map);
        return {};
    }
    if (the_base_time_is_a_float && parts.digits_of_the_fraction != 0) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_map);
        return {};
    }
    return at;
}

// The duration that the seconds and the fraction give, where it lies inside D with no loss. No step
// overflows: the pair is compared with the pairs of the ends of D before any product.
template <duration_of_rfc9581 D>
constexpr bool the_parts_give_the_duration(const parts_of_an_extended_time &parts, D &value) noexcept
{
    using rep = typename D::rep;
    constexpr std::chrono::seconds one_second{1};
    constexpr auto units_of_a_second = static_cast<std::uint64_t>(D{one_second}.count());
    constexpr std::int64_t least_seconds = std::chrono::floor<std::chrono::seconds>(D::min()).count();
    constexpr std::int64_t greatest_seconds =
        std::chrono::duration_cast<std::chrono::seconds>(D::max()).count();
    constexpr D least_rest = D::min() % one_second;
    constexpr std::int64_t least_fraction =
        (least_rest < D::zero() ? least_rest + D{one_second} : least_rest).count();
    constexpr std::int64_t greatest_fraction = (D::max() % one_second).count();

    const std::uint64_t units_of_the_key = ten_to_the(parts.digits_of_the_fraction);
    const std::uint64_t carried_seconds = parts.fraction / units_of_the_key;
    const std::uint64_t rest = parts.fraction % units_of_the_key;
    if (carried_seconds > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        parts.seconds > std::numeric_limits<std::int64_t>::max() - static_cast<std::int64_t>(carried_seconds))
        [[unlikely]]
        return false;
    const std::int64_t seconds = parts.seconds + static_cast<std::int64_t>(carried_seconds);
    std::uint64_t units = 0;
    if (units_of_the_key >= units_of_a_second) {
        const std::uint64_t finer_by = units_of_the_key / units_of_a_second;
        if (rest % finer_by != 0) [[unlikely]]
            return false;
        units = rest / finer_by;
    } else {
        units = rest * (units_of_a_second / units_of_the_key);
    }
    const std::pair<std::int64_t, std::int64_t> found{seconds, static_cast<std::int64_t>(units)};
    if (found < std::pair{least_seconds, least_fraction} ||
        found > std::pair{greatest_seconds, greatest_fraction}) [[unlikely]]
        return false;
    const D fraction{static_cast<rep>(units)};
    value = seconds >= 0 ? D{std::chrono::seconds{seconds}} + fraction
                         : D{std::chrono::seconds{seconds + 1}} + (fraction - D{one_second});
    return true;
}

// Reads the content of tag 1001 or 1002 into a time or a duration of the standard library.
template <byte B, extended_time_or_duration T, class Report>
constexpr cursor<B> read_behind_the_tag_of_rfc9581(cursor<B> at, T &value, std::span<const B> encoded,
                                                   Report &report) noexcept
{
    const std::size_t place_of_the_map = encoded.size() - at.remaining();
    parts_of_an_extended_time parts{};
    at = read_the_map_of_an_extended_time(std::move(at), parts, encoded, report);
    if (!at) [[unlikely]]
        return {};
    typename duration_of_the_extended_type<T>::type duration{};
    if (!the_parts_give_the_duration(parts, duration)) [[unlikely]] {
        report(errc::result_out_of_range, place_of_the_map);
        return {};
    }
    value = T{duration};
    return at;
}

template <byte B, extended_time_or_duration T, class Report>
constexpr cursor<B> read_the_extended_type(cursor<B> at, T &value, std::span<const B> encoded,
                                           Report &report) noexcept
{
    const std::size_t place_of_the_tag = encoded.size() - at.remaining();
    head tag{};
    at = read_head_or_report(std::move(at), tag, encoded, report);
    if (!at) [[unlikely]]
        return {};
    if (tag.major != major_type::tag || tag.argument != tag_of_the_extended_type<T>) [[unlikely]] {
        report(errc::incorrect_type, place_of_the_tag);
        return {};
    }
    return read_behind_the_tag_of_rfc9581(std::move(at), value, encoded, report);
}

template <byte B>
[[gnu::cold]] constexpr cursor<B>
read_the_whole_seconds_of_an_extended_time(cursor<B> at, std::chrono::sys_seconds &value) noexcept
{
    no_report report;
    parts_of_an_extended_time parts{};
    at = read_the_map_of_an_extended_time(std::move(at), parts, std::span<const B>{}, report);
    if (!at || parts.fraction != 0) [[unlikely]]
        return {};
    value = std::chrono::sys_seconds{std::chrono::seconds{parts.seconds}};
    return at;
}

template <byte B, extended_time_or_duration T> constexpr cursor<B> read(cursor<B> at, T &value) noexcept
{
    no_report report;
    return read_the_extended_type(std::move(at), value, std::span<const B>{}, report);
}

template <byte B> constexpr cursor<B> read_the_tag_number(cursor<B> at, std::uint64_t number) noexcept
{
    head found{};
    at = read_head(std::move(at), found);
    if (found.major != major_type::tag || found.argument != number) [[unlikely]]
        return {};
    return at;
}

// The one read of the tag of a type: a tag that must come, an optional tag, or no tag. An optional tag is
// passed where the next head is that tag; any other head stays for the content.
template <byte B> constexpr cursor<B> read_the_tag(cursor<B> at, tag_of_the_type tag) noexcept
{
    if (tag.requirement == tag_requirement::tag)
        return read_the_tag_number(std::move(at), tag.number);
    if (tag.requirement == tag_requirement::optional_tag) {
        head found{};
        if (at.reads_the_next_head(found) && found.major == major_type::tag && found.argument == tag.number)
            return read_the_tag_number(std::move(at), tag.number);
    }
    return at;
}

template <byte B, class T, tag_of_the_type Tag>
constexpr cursor<B> read(cursor<B> at, basic_tagged_item<T, Tag> &value)
{
    return read(read_the_tag(std::move(at), Tag), value.content);
}

template <structure T, byte B, class Report>
constexpr cursor<B> read_structure(cursor<B> at, T &value, std::span<const B> encoded, Report &report);

template <byte B, structure T> constexpr cursor<B> read(cursor<B> at, T &value)
{
    no_report report;
    return read_structure(std::move(at), value, std::span<const B>{}, report);
}

template <byte B, class... Ts, class Report>
constexpr cursor<B> read_the_alternative_that_the_head_selects(cursor<B> at, std::variant<Ts...> &value,
                                                               std::span<const B> encoded, Report &report);

template <data_item T, byte B> constexpr decode_result find_the_error(std::span<const B> encoded);

template <data_item T, byte B>
constexpr decode_result find_the_error_inside(std::span<const B> encoded, std::size_t place)
{
    decode_result inside = find_the_error<T>(encoded.subspan(place));
    inside.offset += place;
    return inside;
}

template <byte B>
[[gnu::cold]] constexpr decode_result find_the_error_of_the_head(std::span<const B> encoded) noexcept
{
    if (encoded.empty())
        return {encoded.size(), errc::unexpected_end};
    const std::size_t place_of_the_head = 0;
    const std::uint8_t initial_byte = to_uint8(encoded.front());
    const major_type major{
        static_cast<std::uint8_t>(initial_byte >> rfc8949::bits_of_additional_information)};
    const auto information =
        static_cast<std::uint8_t>(initial_byte & rfc8949::mask_of_additional_information);
    const bool has_a_length = major == major_type::byte_string || major == major_type::text_string ||
                              major == major_type::array || major == major_type::map;
    if (information == rfc8949::information_of_indefinite_length && has_a_length)
        return {place_of_the_head, errc::indefinite_length};
    if (information > rfc8949::greatest_information_with_following_bytes)
        return {place_of_the_head, errc::not_well_formed};
    head found{};
    if (!read_head(start_at(encoded), found))
        return {encoded.size(), errc::unexpected_end};
    if (is_a_reserved_two_byte_encoding_of_a_simple_value(found))
        return {place_of_the_head, errc::not_well_formed};
    return {place_of_the_head, errc{}};
}

// The error of an item that is a tag of the type and then its content T.
template <class T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error_behind_the_tag_of_the_type(std::span<const B> encoded,
                                                                                tag_of_the_type tag)
{
    const std::size_t place_of_the_tag = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    const cursor<B> content = read_the_tag(start_at(encoded), tag);
    if (!content)
        return {place_of_the_tag, errc::incorrect_type};
    return find_the_error_inside<T>(encoded, encoded.size() - content.remaining());
}

template <data_item T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error_of_an_item_with_no_tag(std::span<const B> encoded)
{
    const std::size_t place_of_the_head = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    head found{};
    cursor<B> next = read_head(start_at(encoded), found);
    if (!takes<T>(found))
        return {place_of_the_head, errc::incorrect_type};
    if constexpr (integer_of_128_bits<T> || is_the_bignum<T> || big_integer_of_a_library<T>) {
        const errc when_the_item_is_read =
            is_the_bignum<T> ? errc::not_well_formed : errc::result_out_of_range;
        if (found.major != major_type::tag)
            return {place_of_the_head, when_the_item_is_read};
        const std::size_t place_of_the_bytes = encoded.size() - next.remaining();
        const decode_result of_the_head_of_the_bytes =
            find_the_error_of_the_head(encoded.subspan(place_of_the_bytes));
        if (of_the_head_of_the_bytes.ec != errc{})
            return {place_of_the_bytes + of_the_head_of_the_bytes.offset, of_the_head_of_the_bytes.ec};
        head of_the_bytes{};
        cursor<B> after_the_head = read_head(std::move(next), of_the_bytes);
        if (of_the_bytes.major != major_type::byte_string)
            return {place_of_the_bytes, errc::incorrect_type};
        if (!split_at(std::move(after_the_head), of_the_bytes.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        return {place_of_the_head, when_the_item_is_read};
    } else if constexpr (typed_array_that_is_read<T>) {
        using E = std::ranges::range_value_t<T>;
        if (found.major == major_type::array) {
            if constexpr (is_a_std_array<T>) {
                if (found.argument != std::tuple_size_v<T>)
                    return {place_of_the_head, errc::incorrect_type};
            }
            for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
                E probe{};
                const std::size_t place = encoded.size() - next.remaining();
                next = read(std::move(next), probe);
                if (!next)
                    return find_the_error_inside<E>(encoded, place);
            }
            return {place_of_the_head, errc::not_well_formed};
        }
        if (order_that_the_tag_states<E>(found.argument) == order_of_a_typed_array::none)
            return {place_of_the_head, errc::incorrect_type};
        const std::size_t place_of_the_bytes = encoded.size() - next.remaining();
        const decode_result of_the_head_of_the_bytes =
            find_the_error_of_the_head(encoded.subspan(place_of_the_bytes));
        if (of_the_head_of_the_bytes.ec != errc{})
            return {place_of_the_bytes + of_the_head_of_the_bytes.offset, of_the_head_of_the_bytes.ec};
        head of_the_bytes{};
        cursor<B> after_the_head = read_head(std::move(next), of_the_bytes);
        if (of_the_bytes.major != major_type::byte_string)
            return {place_of_the_bytes, errc::incorrect_type};
        if (!split_at(std::move(after_the_head), of_the_bytes.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        if (!the_bytes_hold_whole_elements<E>(of_the_bytes.argument))
            return {place_of_the_head, errc::incorrect_type};
        if constexpr (is_a_std_array<T>) {
            if (of_the_bytes.argument / sizeof(E) != std::tuple_size_v<T>)
                return {place_of_the_head, errc::incorrect_type};
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (set<T>) {
        std::size_t place_of_the_array = place_of_the_head;
        if (found.major == major_type::tag) {
            place_of_the_array = encoded.size() - next.remaining();
            const decode_result of_the_head_of_the_array =
                find_the_error_of_the_head(encoded.subspan(place_of_the_array));
            if (of_the_head_of_the_array.ec != errc{})
                return {place_of_the_array + of_the_head_of_the_array.offset, of_the_head_of_the_array.ec};
            next = read_head(std::move(next), found);
            if (found.major != major_type::array)
                return {place_of_the_array, errc::incorrect_type};
        }
        T probe{};
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            typename T::key_type key{};
            const std::size_t place = encoded.size() - next.remaining();
            next = read(std::move(next), key);
            if (!next)
                return find_the_error_inside<typename T::key_type>(encoded, place);
            if (!probe.insert(std::move(key)).second)
                return {place, errc::duplicate_key};
        }
        return {place_of_the_array, errc::not_well_formed};
    } else if constexpr (array_of_items<T>) {
        for (std::uint64_t read_elements = 0; read_elements < found.argument; ++read_elements) {
            std::ranges::range_value_t<T> probe{};
            const std::size_t place = encoded.size() - next.remaining();
            next = read(std::move(next), probe);
            if (!next)
                return find_the_error_inside<std::ranges::range_value_t<T>>(encoded, place);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (tuple_of_items<T>) {
        decode_result of_the_first_element_that_fails{place_of_the_head, errc::not_well_formed};
        const auto the_element_is_read = [&]<std::size_t I>(std::in_place_index_t<I>) {
            std::tuple_element_t<I, T> probe{};
            const std::size_t place = encoded.size() - next.remaining();
            next = read(std::move(next), probe);
            if (!next)
                of_the_first_element_that_fails =
                    find_the_error_inside<std::tuple_element_t<I, T>>(encoded, place);
            return bool{next};
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            std::ignore = (the_element_is_read(std::in_place_index<I>) && ...);
        }(std::make_index_sequence<std::tuple_size_v<T>>{});
        return of_the_first_element_that_fails;
    } else if constexpr (map<T>) {
        T probe{};
        for (std::uint64_t read_pairs = 0; read_pairs < found.argument; ++read_pairs) {
            typename T::key_type key{};
            const std::size_t place_of_the_key = encoded.size() - next.remaining();
            next = read(std::move(next), key);
            if (!next)
                return find_the_error_inside<typename T::key_type>(encoded, place_of_the_key);
            const auto [place, inserted] = probe.try_emplace(std::move(key));
            if (!inserted)
                return {place_of_the_key, errc::duplicate_key};
            const std::size_t place_of_the_value = encoded.size() - next.remaining();
            next = read(std::move(next), place->second);
            if (!next)
                return find_the_error_inside<typename T::mapped_type>(encoded, place_of_the_value);
        }
        return {place_of_the_head, errc::not_well_formed};
    } else if constexpr (character<T>) {
        const front_and_rest<B> content = split_at(std::move(next), found.argument);
        if (!content.rest())
            return {encoded.size(), errc::unexpected_end};
        if (content.front().size() > rfc3629::most_octets_of_a_character)
            return {place_of_the_head, errc::result_out_of_range};
        for (std::span<const B> left = content.front(); !left.empty();) {
            const character_and_its_octets first = first_character_of(left);
            if (first.count_of_octets == 0)
                return {place_of_the_head, errc::invalid_utf8};
            left = left.subspan(first.count_of_octets);
        }
        return {place_of_the_head, errc::result_out_of_range};
    } else if constexpr (string<T>) {
        if (!split_at(std::move(next), found.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        return {place_of_the_head, errc::invalid_utf8};
    } else if constexpr (byte_string_of_fixed_size<T>) {
        if (!split_at(std::move(next), found.argument).rest())
            return {encoded.size(), errc::unexpected_end};
        return {place_of_the_head, errc::not_well_formed};
    } else {
        return {place_of_the_head, errc::result_out_of_range};
    }
}

// The error of the content of tag 1 or tag 100, which starts at the start of `encoded`.
template <tagged_standard_type T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error_behind_the_tag(std::span<const B> encoded)
{
    const std::size_t place_of_the_content = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    head found{};
    std::ignore = read_head(start_at(encoded), found);
    const bool is_a_number =
        takes<std::int64_t>(found) || (std::same_as<T, std::chrono::sys_seconds> && takes<double>(found));
    return {place_of_the_content, is_a_number ? errc::result_out_of_range : errc::incorrect_type};
}

template <tagged_standard_type T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error_of_a_standard_type(std::span<const B> encoded)
{
    const std::size_t place_of_the_tag = 0;
    const decode_result of_the_head = find_the_error_of_the_head(encoded);
    if (of_the_head.ec != errc{})
        return of_the_head;
    if constexpr (std::same_as<T, std::chrono::sys_seconds>) {
        head found{};
        cursor<B> behind_the_tag = read_head(start_at(encoded), found);
        if (found.major == major_type::tag && found.argument == tag_of_an_extended_time) {
            const std::size_t place_of_the_map = encoded.size() - behind_the_tag.remaining();
            parts_of_an_extended_time parts{};
            report_of_the_error report;
            if (!read_the_map_of_an_extended_time(std::move(behind_the_tag), parts, encoded, report))
                return report.found;
            return {place_of_the_map, errc::result_out_of_range};
        }
    }
    const cursor<B> content = read_the_tag_number(start_at(encoded), tag_of_the_standard_type<T>);
    if (!content)
        return {place_of_the_tag, errc::incorrect_type};
    const std::size_t place_of_the_content = encoded.size() - content.remaining();
    const decode_result inside = find_the_error_behind_the_tag<T>(encoded.subspan(place_of_the_content));
    return {place_of_the_content + inside.offset, inside.ec};
}

template <data_item T, byte B>
[[gnu::cold]] constexpr decode_result find_the_error(std::span<const B> encoded)
{
    if constexpr (optional_item<T>) {
        return find_the_error<typename T::value_type>(encoded);
    } else if constexpr (structure<T>) {
        T probe{};
        report_of_the_error report;
        std::ignore = read_structure(start_at(encoded), probe, encoded, report);
        return report.found;
    } else if constexpr (is_a_tagged_item<T>) {
        return [&]<class C, tag_of_the_type Tag>(std::type_identity<basic_tagged_item<C, Tag>>) {
            return find_the_error_behind_the_tag_of_the_type<C>(encoded, Tag);
        }(std::type_identity<T>{});
    } else if constexpr (enumeration_that_names_a_tag<T>) {
        return find_the_error_behind_the_tag_of_the_type<std::underlying_type_t<T>>(
            encoded, tag_of_the_enumeration<T>());
    } else if constexpr (enumeration<T>) {
        return find_the_error_of_an_item_with_no_tag<std::underlying_type_t<T>>(encoded);
    } else if constexpr (tagged_standard_type<T>) {
        return find_the_error_of_a_standard_type<T>(encoded);
    } else if constexpr (extended_time_or_duration<T>) {
        T probe{};
        report_of_the_error report;
        std::ignore = read_the_extended_type(start_at(encoded), probe, encoded, report);
        return report.found;
    } else if constexpr (is_a_variant<T>) {
        T probe{};
        report_of_the_error report;
        std::ignore = read_the_alternative_that_the_head_selects(start_at(encoded), probe, encoded, report);
        return report.found;
    } else {
        return find_the_error_of_an_item_with_no_tag<T>(encoded);
    }
}

template <unsigned_integer T>
constexpr std::byte initial_byte_before_the_native_width(major_type major) noexcept
{
    const auto information =
        unsigned{rfc8949::least_information_with_following_bytes} + unsigned{std::countr_zero(sizeof(T))};
    return static_cast<std::byte>(
        (unsigned{std::to_underlying(major)} << rfc8949::bits_of_additional_information) | information);
}

template <unsigned_integer T>
constexpr std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)>
head_in_native_width(major_type major, T argument) noexcept
{
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> head{};
    head.front() = initial_byte_before_the_native_width<T>(major);
    std::uint64_t rest = argument;
    for (std::byte &place : head | std::views::drop(rfc8949::size_of_initial_byte) | std::views::reverse) {
        place = static_cast<std::byte>(rest & rfc8949::mask_of_a_byte);
        rest >>= rfc8949::bits_of_a_byte;
    }
    return head;
}

struct shortest_head {
    std::array<std::byte, rfc8949::size_of_initial_byte + sizeof(std::uint64_t)> bytes;
    std::size_t size;
    constexpr std::span<const std::byte> used() const noexcept { return std::span{bytes}.first(size); }
};

// The head with the shortest argument (RFC 8949, section 3). The count of following bytes comes from the
// count of bits of the argument with no chain of branches, and the bytes of the argument are stored whole.
CBOR_ALWAYS_INLINE constexpr shortest_head head_in_shortest_form(major_type major,
                                                                 std::uint64_t argument) noexcept
{
    constexpr unsigned bits_of_a_byte = 8;
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    const unsigned shifted_major = unsigned{std::to_underlying(major)}
                                   << rfc8949::bits_of_additional_information;
    const auto bits = static_cast<unsigned>(std::bit_width(argument));
    const unsigned doublings = unsigned{bits > std::numeric_limits<std::uint8_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint16_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint32_t>::digits};
    const bool stands_in_the_initial_byte = argument < rfc8949::least_information_with_following_bytes;
    const unsigned information = stands_in_the_initial_byte
                                     ? static_cast<unsigned>(argument)
                                     : rfc8949::least_information_with_following_bytes + doublings;
    const std::uint64_t first_at_the_top = argument << (bits_of_the_argument - (bits_of_a_byte << doublings));
    shortest_head head{};
    head.bytes.front() = static_cast<std::byte>(shifted_major | information);
    std::ranges::copy(
        std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            std::endian::native == std::endian::little ? std::byteswap(first_at_the_top) : first_at_the_top),
        std::span{head.bytes}.subspan(rfc8949::size_of_initial_byte).begin());
    head.size =
        rfc8949::size_of_initial_byte + (stands_in_the_initial_byte ? 0U : std::size_t{1} << doublings);
    return head;
}

// The one write of the tag of a type: an optional tag is written as a tag that must come.
template <class S> constexpr void append_the_tag(S &sink, tag_of_the_type tag)
{
    if (tag.requirement != tag_requirement::not_a_tag)
        sink.put(head_in_shortest_form(major_type::tag, tag.number).used());
}

// The least count of bytes of the tag of a type on the wire: an optional tag can be absent.
constexpr std::size_t least_size_of_the_tag(tag_of_the_type tag) noexcept
{
    if (tag.requirement == tag_requirement::tag)
        return head_in_shortest_form(major_type::tag, tag.number).size;
    return 0;
}

template <class... Ts>
consteval std::size_t least_size_of_the_alternatives(std::type_identity<std::variant<Ts...>>) noexcept
{
    return std::ranges::min({least_size_on_the_wire<Ts>()...});
}

template <class C, tag_of_the_type Tag>
consteval std::size_t least_size_of_a_tagged_item(std::type_identity<basic_tagged_item<C, Tag>>) noexcept
{
    return least_size_of_the_tag(Tag) + least_size_on_the_wire<C>();
}

template <class T, std::size_t... I>
consteval std::size_t least_size_of_the_elements(std::index_sequence<I...>) noexcept
{
    return (std::size_t{} + ... + least_size_on_the_wire<std::tuple_element_t<I, T>>());
}

template <class T> consteval std::size_t least_size_on_the_wire() noexcept
{
    if constexpr (structure<T>) {
        return least_size_of_a_structure<T>();
    } else if constexpr (is_a_variant<T>) {
        return least_size_of_the_alternatives(std::type_identity<T>{});
    } else if constexpr (is_a_tagged_item<T>) {
        return least_size_of_a_tagged_item(std::type_identity<T>{});
    } else if constexpr (tagged_standard_type<T>) {
        return head_in_shortest_form(major_type::tag, tag_of_the_standard_type<T>).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (enumeration_that_names_a_tag<T>) {
        return least_size_of_the_tag(tag_of_the_enumeration<T>()) + rfc8949::size_of_initial_byte;
    } else if constexpr (extended_time_or_duration<T>) {
        return head_in_shortest_form(major_type::tag, tag_of_the_extended_type<T>).size +
               rfc8949::size_of_initial_byte;
    } else if constexpr (byte_string_of_fixed_size<T>) {
        return head_in_shortest_form(major_type::byte_string, std::tuple_size_v<T>).size +
               std::tuple_size_v<T>;
    } else if constexpr (std_array_of_numbers<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               std::tuple_size_v<T> * rfc8949::size_of_initial_byte;
    } else if constexpr (std_array<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               std::tuple_size_v<T> * least_size_on_the_wire<std::ranges::range_value_t<T>>();
    } else if constexpr (tuple_of_items<T>) {
        return head_in_shortest_form(major_type::array, std::tuple_size_v<T>).size +
               least_size_of_the_elements<T>(std::make_index_sequence<std::tuple_size_v<T>>{});
    } else {
        static_assert(is_an_optional<T> || scalar<T> || character<T> || string<T> || enumeration<T> ||
                          array_of_any_count<T> || typed_array_that_is_read<T> || set<T> || map<T> ||
                          is_the_bignum<T> || integer_of_128_bits<T> || big_integer_of_a_library<T>,
                      "cbor: each kind of item names the least size it takes on the wire");
        return rfc8949::size_of_initial_byte;
    }
}

struct head_in_two_words {
    std::uint64_t first_eight_bytes_as_they_stand_in_memory;
    std::byte ninth_byte;
    std::size_t size;
    constexpr std::array<std::byte, sizeof(std::uint64_t)> first_eight_bytes() const noexcept
    {
        return std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            first_eight_bytes_as_they_stand_in_memory);
    }
    constexpr operator shortest_head() const noexcept
    {
        shortest_head head{};
        std::ranges::copy(first_eight_bytes(), head.bytes.begin());
        head.bytes.back() = ninth_byte;
        head.size = size;
        return head;
    }
};

CBOR_ALWAYS_INLINE constexpr head_in_two_words head_as_two_words(major_type major,
                                                                 std::uint64_t argument) noexcept
{
    constexpr unsigned bits_of_a_byte = 8;
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    const unsigned shifted_major = unsigned{std::to_underlying(major)}
                                   << rfc8949::bits_of_additional_information;
    const auto bits = static_cast<unsigned>(std::bit_width(argument));
    const unsigned doublings = unsigned{bits > std::numeric_limits<std::uint8_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint16_t>::digits} +
                               unsigned{bits > std::numeric_limits<std::uint32_t>::digits};
    const bool stands_in_the_initial_byte = argument < rfc8949::least_information_with_following_bytes;
    const unsigned information = stands_in_the_initial_byte
                                     ? static_cast<unsigned>(argument)
                                     : rfc8949::least_information_with_following_bytes + doublings;
    const std::uint64_t first_at_the_top = argument << (bits_of_the_argument - (bits_of_a_byte << doublings));
    const std::uint64_t first_eight_in_the_order_of_the_wire =
        (std::uint64_t{shifted_major | information} << (bits_of_the_argument - bits_of_a_byte)) |
        (first_at_the_top >> bits_of_a_byte);
    const std::uint64_t argument_in_the_order_of_the_wire = std::byteswap(first_at_the_top);
    return {std::endian::native == std::endian::little
                ? (argument_in_the_order_of_the_wire << bits_of_a_byte) |
                      std::uint64_t{shifted_major | information}
                : first_eight_in_the_order_of_the_wire,
            static_cast<std::byte>(first_at_the_top & std::numeric_limits<std::uint8_t>::max()),
            rfc8949::size_of_initial_byte + (stands_in_the_initial_byte ? 0U : std::size_t{1} << doublings)};
}

// The bits of a floating-point number in a narrower format, where that format has a number of the same class;
// zero where it has none. Its caller accepts the bits only where bits_in_a_wider_format gives the number
// again.
constexpr std::uint64_t bits_in_a_narrower_format(std::uint64_t bits, binary_format from,
                                                  binary_format to) noexcept
{
    const std::uint64_t sign = bits >> (from.bits_of_exponent + from.bits_of_significand);
    const std::uint64_t exponent = (bits >> from.bits_of_significand) & from.greatest_exponent();
    const std::uint64_t significand = bits & from.mask_of_significand();
    const unsigned fewer_bits_of_significand = from.bits_of_significand - to.bits_of_significand;
    const std::uint64_t narrower_sign = sign << (to.bits_of_exponent + to.bits_of_significand);
    const std::uint64_t least_exponent_of_a_normal_number = from.bias() - to.bias() + 1;
    if (exponent == from.greatest_exponent())
        return narrower_sign | (to.greatest_exponent() << to.bits_of_significand) |
               (significand >> fewer_bits_of_significand);
    if (exponent >= least_exponent_of_a_normal_number) {
        const std::uint64_t narrower_exponent = exponent - (from.bias() - to.bias());
        if (narrower_exponent >= to.greatest_exponent())
            return 0;
        return narrower_sign | (narrower_exponent << to.bits_of_significand) |
               (significand >> fewer_bits_of_significand);
    }
    const std::uint64_t places_below_the_normal_numbers = least_exponent_of_a_normal_number - exponent;
    if (exponent == 0 || places_below_the_normal_numbers > to.bits_of_significand)
        return narrower_sign;
    const std::uint64_t with_the_leading_one = (std::uint64_t{1} << from.bits_of_significand) | significand;
    return narrower_sign |
           ((with_the_leading_one >> fewer_bits_of_significand) >> places_below_the_normal_numbers);
}

// The shortest floating-point encoding that preserves the value (RFC 8949, section 4.1). A number with a bit
// in the part of its significand that a narrower format drops keeps its width after one test of those bits.
CBOR_ALWAYS_INLINE constexpr shortest_head
float_in_shortest_form(std::uint64_t bits_of_double_precision) noexcept
{
    constexpr unsigned bits_of_a_byte = 8;
    constexpr unsigned bits_of_the_argument = std::numeric_limits<std::uint64_t>::digits;
    constexpr std::uint64_t dropped_by_single_precision =
        (std::uint64_t{1} << (binary64.bits_of_significand - binary32.bits_of_significand)) - 1;
    constexpr std::uint64_t dropped_by_half_precision =
        (std::uint64_t{1} << (binary32.bits_of_significand - binary16.bits_of_significand)) - 1;
    std::uint64_t bits = bits_of_double_precision;
    unsigned information = rfc8949::information_of_double_precision;
    unsigned bytes_of_the_number = sizeof(std::uint64_t);
    if ((bits & dropped_by_single_precision) == 0) {
        const std::uint64_t single = bits_in_a_narrower_format(bits, binary64, binary32);
        if (bits_in_a_wider_format(single, binary32, binary64) == bits) {
            bits = single;
            information = rfc8949::information_of_single_precision;
            bytes_of_the_number = sizeof(std::uint32_t);
            const std::uint64_t half = bits_in_a_narrower_format(single, binary32, binary16);
            if ((single & dropped_by_half_precision) == 0 &&
                bits_in_a_wider_format(half, binary16, binary32) == single) {
                bits = half;
                information = rfc8949::information_of_half_precision;
                bytes_of_the_number = sizeof(std::uint16_t);
            }
        }
    }
    const std::uint64_t first_at_the_top = bits
                                           << (bits_of_the_argument - bits_of_a_byte * bytes_of_the_number);
    shortest_head head{};
    head.bytes.front() = static_cast<std::byte>((unsigned{std::to_underlying(major_type::simple_or_float)}
                                                 << rfc8949::bits_of_additional_information) |
                                                information);
    std::ranges::copy(
        std::bit_cast<std::array<std::byte, sizeof(std::uint64_t)>>(
            std::endian::native == std::endian::little ? std::byteswap(first_at_the_top) : first_at_the_top),
        std::span{head.bytes}.subspan(rfc8949::size_of_initial_byte).begin());
    head.size = rfc8949::size_of_initial_byte + bytes_of_the_number;
    return head;
}

template <unsigned_integer T> constexpr auto data_item_of(T value) noexcept
{
    return head_in_native_width(major_type::unsigned_integer, value);
}

template <unsigned_integer T>
constexpr void
put_the_head_in_native_width(std::span<std::byte, rfc8949::size_of_initial_byte + sizeof(T)> to,
                             major_type major, T argument) noexcept
{
    if consteval {
        std::ranges::copy(head_in_native_width(major, argument), to.begin());
    } else {
        to.front() = initial_byte_before_the_native_width<T>(major);
        std::ranges::copy(
            std::bit_cast<std::array<std::byte, sizeof(T)>>(
                std::endian::native == std::endian::little ? std::byteswap(argument) : argument),
            to.template subspan<rfc8949::size_of_initial_byte>().begin());
    }
}

template <signed_integer T> constexpr auto data_item_of(T value) noexcept
{
    using argument = std::make_unsigned_t<T>;
    return value < 0 ? head_in_native_width(major_type::negative_integer, static_cast<argument>(~value))
                     : head_in_native_width(major_type::unsigned_integer, static_cast<argument>(value));
}

constexpr std::array<std::byte, rfc8949::size_of_initial_byte>
initial_byte_of_a_simple_value(std::uint8_t information) noexcept
{
    return {static_cast<std::byte>((static_cast<unsigned>(std::to_underlying(major_type::simple_or_float))
                                    << rfc8949::bits_of_additional_information) |
                                   information)};
}

template <boolean T> constexpr auto data_item_of(T value) noexcept
{
    return initial_byte_of_a_simple_value(value ? rfc8949::information_of_true
                                                : rfc8949::information_of_false);
}

template <null T> constexpr auto data_item_of(T) noexcept
{
    return initial_byte_of_a_simple_value(rfc8949::information_of_null);
}

template <undefined T> constexpr auto data_item_of(T) noexcept
{
    return initial_byte_of_a_simple_value(rfc8949::information_of_undefined);
}

constexpr auto data_item_of(float value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint32_t>(value));
}

constexpr auto data_item_of(double value) noexcept
{
    return head_in_native_width(major_type::simple_or_float, std::bit_cast<std::uint64_t>(value));
}

template <byte B, class A> struct growing_sink {
    std::vector<B, A> &destination;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes)
    {
        if constexpr (std::same_as<std::ranges::range_value_t<R>, B>) {
            destination.append_range(bytes);
        } else {
            if consteval {
                destination.append_range(bytes | std::views::transform(cast_to<B>));
            } else {
                if constexpr (std::same_as<B, std::byte>)
                    destination.append_range(std::as_bytes(std::span{bytes}));
                else
                    destination.append_range(bytes | std::views::transform(cast_to<B>));
            }
        }
    }
    constexpr void put_head(const shortest_head &head) { put(head.used()); }
    constexpr std::span<B> room_for(std::size_t count)
    {
        const std::size_t size_before = destination.size();
        destination.resize(saturating_add(size_before, count));
        return std::span{destination}.subspan(size_before);
    }
};

// A sink that gathers small pieces in a block of a fixed size and appends the block to the std::vector when
// it is full, so that a head costs one store into the block and no growth of the std::vector. Its user calls
// flush() before it reads the std::vector.
inline constexpr std::size_t size_of_the_block_of_a_sink = 256;

// Copies bytes of one byte type to the start of bytes of another: one copy of the whole at run time, and one
// cast for each byte where the compiler evaluates it.
template <byte To, byte From> constexpr void copy_as(std::span<const From> from, std::span<To> to) noexcept
{
    if consteval {
        std::ranges::transform(from, to.begin(), [](From one) { return static_cast<To>(one); });
    } else {
        std::ranges::copy(view_as<To>(from), to.begin());
    }
}
template <byte B, class A> struct blocked_sink {
    std::vector<B, A> &destination;
    std::array<B, size_of_the_block_of_a_sink> block{};
    std::size_t held = 0;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    constexpr void flush()
    {
        destination.append_range(std::span{block}.first(held));
        held = 0;
    }
    CBOR_ALWAYS_INLINE constexpr void put_head(const head_in_two_words &head)
    {
        if (the_room_is_less_than(sizeof(std::uint64_t) + sizeof(std::byte), block.size(), held)) [[unlikely]]
            flush();
        const std::array<std::byte, sizeof(std::uint64_t)> first_eight = head.first_eight_bytes();
        const std::span<B> room = std::span{block}.subspan(held);
        copy_as(std::span<const std::byte>{first_eight}, room);
        room.subspan(first_eight.size()).front() = cast_to<B>(head.ninth_byte);
        held += head.size;
    }
    constexpr void put_head(const shortest_head &head)
    {
        if (the_room_is_less_than(head.bytes.size(), block.size(), held)) [[unlikely]]
            flush();
        copy_as(std::span<const std::byte>{head.bytes}, std::span{block}.subspan(held));
        held += head.size;
    }
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes)
    {
        const std::size_t count = std::ranges::size(bytes);
        if (the_room_is_less_than(count, block.size(), held)) [[unlikely]] {
            flush();
            if (count > block.size()) {
                growing_sink<B, A>{destination}.put(bytes);
                return;
            }
        }
        if constexpr (byte<std::ranges::range_value_t<R>>)
            copy_as(std::span<const std::ranges::range_value_t<R>>{bytes}, std::span{block}.subspan(held));
        else
            std::ranges::transform(bytes, std::span{block}.subspan(held).begin(), cast_to<B>);
        held += count;
    }
};

template <class V> struct size_that_comes_back_after_a_throw {
    V &destination;
    std::size_t size;
    bool is_kept = false;
    constexpr ~size_that_comes_back_after_a_throw()
    {
        if (!is_kept) [[unlikely]]
            destination.resize(size);
    }
};

template <class R>
concept output_range_of_bytes =
    range_of_bytes<R> && std::ranges::sized_range<R> && std::ranges::borrowed_range<R> &&
    std::ranges::output_range<R, std::ranges::range_value_t<R>> &&
    !requires(std::remove_cvref_t<R> &range) { range.push_back(std::ranges::range_value_t<R>{}); };

template <byte B> struct fixed_sink {
    std::span<B> destination;
    std::size_t size = 0;
    bool is_too_small = false;
    bool has_invalid_utf8 = false;
    bool has_a_variant_with_no_value = false;
    bool has_a_date_that_is_no_date = false;
    template <std::ranges::contiguous_range R> constexpr void put(const R &bytes) noexcept
    {
        if (is_too_small || the_room_is_less_than(std::ranges::size(bytes), destination.size(), size))
            [[unlikely]] {
            is_too_small = true;
            return;
        }
        std::ranges::transform(bytes, destination.subspan(size).begin(), cast_to<B>);
        size += std::ranges::size(bytes);
    }
    constexpr std::span<B> room_for(std::size_t count) noexcept
    {
        if (is_too_small || the_room_is_less_than(count, destination.size(), size)) [[unlikely]] {
            is_too_small = true;
            return {};
        }
        const std::span<B> room = destination.subspan(size, count);
        size += count;
        return room;
    }
    constexpr void put_head(const shortest_head &head) noexcept
    {
        if (is_too_small || the_room_is_less_than(head.bytes.size(), destination.size(), size)) [[unlikely]] {
            put(head.used());
            return;
        }
        std::ranges::transform(head.bytes, destination.subspan(size).begin(), cast_to<B>);
        size += head.size;
    }
};

template <class S, scalar T> constexpr void append(S &sink, const T &value)
{
    if constexpr (unsigned_integer<T>) {
        sink.put_head(head_in_shortest_form(major_type::unsigned_integer, value));
    } else if constexpr (signed_integer<T>) {
        using argument = std::make_unsigned_t<T>;
        const bool is_negative = value < 0;
        sink.put_head(
            head_in_shortest_form(is_negative ? major_type::negative_integer : major_type::unsigned_integer,
                                  static_cast<argument>(is_negative ? ~value : value)));
    } else if constexpr (std::same_as<T, double>) {
        sink.put_head(float_in_shortest_form(std::bit_cast<std::uint64_t>(value)));
    } else if constexpr (std::same_as<T, float>) {
        sink.put_head(float_in_shortest_form(
            bits_in_a_wider_format(std::bit_cast<std::uint32_t>(value), binary32, binary64)));
    } else if constexpr (simple<T>) {
        sink.put_head(head_in_shortest_form(major_type::simple_or_float, value.number()));
    } else {
        sink.put(data_item_of(value));
    }
}

#if defined(__SIZEOF_INT128__)
constexpr std::array<std::byte, bytes_of_128_bits>
bytes_in_network_byte_order_of(unsigned_integer_of_128_bits number) noexcept
{
    const auto upper = static_cast<std::uint64_t>(number >> bits_of_64_bits);
    const auto lower = static_cast<std::uint64_t>(number & std::numeric_limits<std::uint64_t>::max());
    const std::array<std::uint64_t, 2> in_network_byte_order{
        std::endian::native == std::endian::little ? std::byteswap(upper) : upper,
        std::endian::native == std::endian::little ? std::byteswap(lower) : lower};
    return std::bit_cast<std::array<std::byte, bytes_of_128_bits>>(in_network_byte_order);
}

// A value that fits a basic integer is written as one, as the preferred serialization demands (RFC 8949,
// sections 3.4.3 and 4.1); every other value is a bignum whose byte string has no leading zero byte.
template <class S, integer_of_128_bits T> constexpr void append(S &sink, const T &value)
{
    bool is_negative = false;
    if constexpr (std::same_as<T, signed_integer_of_128_bits>)
        is_negative = value < 0;
    const auto as_stored = static_cast<unsigned_integer_of_128_bits>(value);
    const unsigned_integer_of_128_bits number = is_negative ? ~as_stored : as_stored;
    const auto upper = static_cast<std::uint64_t>(number >> bits_of_64_bits);
    const auto lower = static_cast<std::uint64_t>(number & std::numeric_limits<std::uint64_t>::max());
    if (upper == 0) {
        sink.put_head(head_in_shortest_form(
            is_negative ? major_type::negative_integer : major_type::unsigned_integer, lower));
        return;
    }
    const std::array<std::byte, bytes_of_128_bits> bytes = bytes_in_network_byte_order_of(number);
    const auto leading_zero_bytes =
        static_cast<std::size_t>(std::countl_zero(upper)) / rfc8949::bits_of_a_byte;
    const std::span<const std::byte> without_leading_zeroes =
        std::span<const std::byte>{bytes}.subspan(leading_zero_bytes);
    sink.put_head(head_in_shortest_form(major_type::tag,
                                        is_negative ? tag_of_a_negative_bignum : tag_of_an_unsigned_bignum));
    sink.put_head(head_in_shortest_form(major_type::byte_string, without_leading_zeroes.size()));
    sink.put(without_leading_zeroes);
}
#endif

template <class S, enumeration T> constexpr void append(S &sink, const T &value)
{
    append_the_tag(sink, tag_of_the_enumeration<T>());
    append(sink, std::to_underlying(value));
}

template <class S> constexpr void append(S &sink, const std::chrono::sys_seconds &value)
{
    sink.put(head_in_shortest_form(major_type::tag, tag_of_an_epoch_based_time).used());
    append(sink, std::int64_t{value.time_since_epoch().count()});
}

// Writes tag 1001 or 1002 with a map: key 1 with the whole seconds, and for a type finer than a second the
// key of its unit with the fraction, which is never negative (RFC 9581, section 3.3).
template <class S, extended_time_or_duration T> constexpr void append(S &sink, const T &value)
{
    using D = typename duration_of_the_extended_type<T>::type;
    constexpr std::chrono::seconds one_second{1};
    constexpr auto units_of_a_second = static_cast<std::uint64_t>(D{one_second}.count());
    D since{};
    if constexpr (is_an_extended_time<T>)
        since = value.time_since_epoch();
    else
        since = value;
    const bool has_a_fraction = units_of_a_second != 1;
    sink.put_head(head_as_two_words(major_type::tag, tag_of_the_extended_type<T>));
    sink.put_head(head_as_two_words(major_type::map, has_a_fraction ? 2U : 1U));
    sink.put_head(head_as_two_words(major_type::unsigned_integer, key_of_the_base_time));
    const std::int64_t seconds = std::chrono::floor<std::chrono::seconds>(since).count();
    sink.put_head(head_as_two_words(seconds < 0 ? major_type::negative_integer : major_type::unsigned_integer,
                                    static_cast<std::uint64_t>(seconds < 0 ? ~seconds : seconds)));
    if constexpr (!std::same_as<D, std::chrono::seconds>) {
        D fraction = since % one_second;
        if (fraction < D::zero())
            fraction += one_second;
        constexpr unsigned digits = static_cast<unsigned>(std::ranges::distance(
            std::views::iota(0U) |
            std::views::take_while([](unsigned d) { return ten_to_the(d) < units_of_a_second; })));
        sink.put_head(head_as_two_words(major_type::negative_integer, digits - 1));
        sink.put_head(
            head_as_two_words(major_type::unsigned_integer,
                              std::clamp<std::uint64_t>(static_cast<std::uint64_t>(fraction.count()), 0,
                                                        units_of_a_second - 1)));
    }
}

template <class S, is_the_bignum T> constexpr void append(S &, const T &)
{
    static_assert(false, "cbor: a cbor::bignum is read and is not written: write an integer of 128 bits");
}

template <class S> constexpr void append(S &sink, const std::chrono::year_month_day &value)
{
    if (!value.ok()) [[unlikely]] {
        sink.has_a_date_that_is_no_date = true;
        return;
    }
    sink.put(head_in_shortest_form(major_type::tag, tag_of_the_days_since_the_epoch).used());
    append(sink, saturating_days(std::chrono::sys_days{value}.time_since_epoch().count()));
}

template <class S, character T> constexpr void append(S &sink, T value)
{
    const auto scalar_value = char32_t{std::bit_cast<std::make_unsigned_t<T>>(value)};
    const std::size_t count = count_of_octets_of(scalar_value);
    if (!is_a_unicode_scalar_value(scalar_value) || count > most_octets_of_one<T>) [[unlikely]] {
        sink.has_invalid_utf8 = true;
        return;
    }
    std::array<std::byte, rfc3629::most_octets_of_a_character> octets{};
    const std::uint8_t marker_of_the_first_octet = count == 2   ? rfc3629::first_octet_of_two
                                                   : count == 3 ? rfc3629::first_octet_of_three
                                                   : count == 4 ? rfc3629::first_octet_of_four
                                                                : std::uint8_t{0};
    char32_t bits_left = scalar_value;
    for (std::byte &octet : std::span{octets}.first(count).subspan(1) | std::views::reverse) {
        octet = static_cast<std::byte>(rfc3629::tail_octet | (bits_left & rfc3629::bits_of_a_tail_octet));
        bits_left >>= rfc3629::count_of_bits_of_a_tail_octet;
    }
    octets.front() = static_cast<std::byte>(marker_of_the_first_octet | bits_left);
    sink.put(head_in_shortest_form(major_type::text_string, count).used());
    sink.put(std::span<const std::byte>{octets}.first(count));
}

template <class S, string T> constexpr void append(S &sink, const T &value)
{
#if defined(WITH_UTF8CHECKS)
    if constexpr (is_a_checked_text_string<T>) {
        if (!is_valid_utf8(value)) [[unlikely]]
            sink.has_invalid_utf8 = true;
    }
#endif
    sink.put(head_in_shortest_form(major_type_of<T>, value.size()).used());
    sink.put(value);
}

template <class S, byte_string_of_fixed_size T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::byte_string, std::tuple_size_v<T>).used());
    sink.put(value);
}

template <class S, deque_or_list_of_numbers T> constexpr void append(S &sink, const T &value)
{
    using E = std::ranges::range_value_t<T>;
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_a_typed_array<E>()));
    sink.put_head(head_in_shortest_form(major_type::byte_string, value.size() * sizeof(E)));
    for (const E element : value)
        sink.put(little_endian_bytes_of(element));
}

template <class S, contiguous_numbers T> constexpr void append(S &sink, const T &value)
{
    using E = std::ranges::range_value_t<T>;
    const std::span<const E> elements{value};
    sink.put_head(head_in_shortest_form(major_type::tag, tag_of_a_typed_array<E>()));
    sink.put_head(head_in_shortest_form(major_type::byte_string, elements.size_bytes()));
    put_the_elements(sink, elements);
}

template <class S, class T>
    requires array_of_items<T> || span_of_items<T>
constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::array, value.size()).used());
    for (const auto &element : value)
        append(sink, element);
}

template <class S, optional_item T> constexpr void append(S &sink, const T &value)
{
    if (value)
        append(sink, *value);
    else
        append(sink, nullptr);
}

template <class S, tuple_of_items T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::array, std::tuple_size_v<T>).used());
    std::apply([&](const auto &...element) { (append(sink, element), ...); }, value);
}

template <class S, set T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::tag, tag_of_a_set).used());
    sink.put(head_in_shortest_form(major_type::array, value.size()).used());
    for (const auto &element : value)
        append(sink, element);
}

template <class S, structure T> constexpr void append(S &sink, const T &value);

template <class S, class T, tag_of_the_type Tag>
constexpr void append(S &sink, const basic_tagged_item<T, Tag> &value)
{
    append_the_tag(sink, Tag);
    append(sink, value.content);
}

template <class S, map T> constexpr void append(S &sink, const T &value)
{
    sink.put(head_in_shortest_form(major_type::map, value.size()).used());
    for (const auto &[key, mapped] : value) {
        append(sink, key);
        append(sink, mapped);
    }
}

template <range_of_bytes R>
constexpr std::span<const std::ranges::range_value_t<R>> bytes_of(const R &encoded) noexcept
{
    return std::span<const std::ranges::range_value_t<R>>{encoded};
}

} // namespace detail
} // namespace cbor

#if defined(WITH_GMP)
#include "gmp.hpp"
#endif

#endif
