// The concepts of the C++ types that stand for a data item (RFC 8949, section 3.1).
// https://www.rfc-editor.org/rfc/rfc8949#section-3.1
#ifndef CBOR_DETAIL_CONCEPTS_HPP
#define CBOR_DETAIL_CONCEPTS_HPP

#include "tags.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace cbor::detail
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
concept number_of_a_typed_array = unsigned_integer<E> || signed_integer<E> || floating_point<E>;

template <class E>
concept element_of_a_typed_array = number_of_a_typed_array<E>
#if defined(__STDCPP_FLOAT16_T__)
                                   || std::same_as<E, std::float16_t>
#endif
    ;

inline constexpr unsigned constant_bits_of_a_typed_array = 0b010U << 5U;
inline constexpr unsigned place_of_the_field_f = 4;
inline constexpr unsigned place_of_the_field_s = 3;
inline constexpr unsigned place_of_the_field_e = 2;

template <element_of_a_typed_array E>
inline constexpr unsigned shift_of_a_typed_array = unsigned{std::countr_zero(sizeof(E))};

template <element_of_a_typed_array E>
constexpr bool the_bytes_hold_whole_elements(std::uint64_t count_of_bytes) noexcept
{
    return count_of_bytes % sizeof(E) == 0;
}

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

template <class T>
concept extended_time_or_duration = is_an_extended_time<T> || duration_of_rfc9581<T>;

inline constexpr std::uint64_t tag_of_an_extended_time = 1001;
inline constexpr std::uint64_t tag_of_a_duration = 1002;
template <extended_time_or_duration T>
inline constexpr std::uint64_t tag_of_the_extended_type =
    is_an_extended_time<T> ? tag_of_an_extended_time : tag_of_a_duration;

template <class T> struct duration_of_the_extended_type : std::type_identity<T> {};
template <class D> struct duration_of_the_extended_type<std::chrono::sys_time<D>> : std::type_identity<D> {};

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

template <class T>
concept optional_item = is_an_optional<T> && is_an_item_or_null<T>;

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
    a_map_takes_the_key<K> && !std::same_as<K, bool> && !std::same_as<K, std::byte>;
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

template <class V, class Container> constexpr V value_with_the_allocator_of(const Container &container)
{
    if constexpr (requires { typename Container::allocator_type; }) {
        if constexpr (std::allocator_traits<typename Container::allocator_type>::is_always_equal::value)
            return V{};
        else
            return std::make_obj_using_allocator<V>(container.get_allocator());
    } else if constexpr (requires { container.keys().get_allocator(); }) {
        return value_with_the_allocator_of<V>(container.keys());
    } else {
        return V{};
    }
}

template <class T>
concept has_an_allocator_with_a_state = requires(T &value) {
    value.clear();
    value.get_allocator();
} && !std::allocator_traits<typename T::allocator_type>::is_always_equal::value;

template <class T> constexpr void empty_and_keep_the_allocator(T &value)
{
    if constexpr (has_an_allocator_with_a_state<T>)
        value.clear();
    else
        value = T{};
}

template <class T>
concept has_a_description = sizeof(cbor::describe_members<T>) != 0 &&
                            !requires { typename cbor::describe_members<T>::is_the_primary_template; };

template <class T>
concept lists_its_elements = has_a_description<T> && requires { cbor::describe_members<T>::elements; };

template <class T>
concept lists_its_members =
    has_a_description<T> && (requires { cbor::describe_members<T>::pointers; } || lists_its_elements<T>);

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

template <class T>
concept enumeration_that_names_a_tag = enumeration<T> && has_a_description<T> &&
                                       tag_of_the_enumeration<T>().requirement != tag_requirement::not_a_tag;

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

template <class T, tag_of_the_type Tag>
inline constexpr bool is_a_tagged_data_item<basic_tagged_item<T, Tag>> = data_item<T>;

template <class T> inline constexpr bool is_a_variant = false;
template <class... Ts> inline constexpr bool is_a_variant<std::variant<Ts...>> = true;

template <class T> struct views_in : std::bool_constant<std::ranges::view<T>> {};
template <class T>
    requires is_a_vector<T> || is_a_deque_or_a_list<T>
struct views_in<T> : views_in<std::ranges::range_value_t<T>> {};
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

} // namespace cbor::detail

#endif
