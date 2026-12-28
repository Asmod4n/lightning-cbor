// One input goes through every way of the public API that takes its type. A table of a test file calls one of
// these functions for each row. The message of a failure names the row and the way.
#ifndef TEST_WAYS_HPP
#define TEST_WAYS_HPP

#include <cbor/chrono.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <source_location>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace ways
{

using bytes = std::vector<std::byte>;
using cbor::errc;

template <class T> constexpr bytes encoded(const T &value)
{
    bytes item;
    cbor::structs::encode(item, value);
    return item;
}

template <class T> constexpr bytes encoded_by_schema(const T &value)
{
    bytes item;
    cbor::schema::encode(item, value);
    return item;
}

constexpr bool is_a_success(const cbor::decode_result &r)
{
    return static_cast<bool>(r);
}

// A float compares by its bits, so -0.0 and a NaN are told apart. A span compares by its elements.
template <class T> constexpr bool are_equal(const T &a, const T &b)
{
    using bits = std::array<std::byte, sizeof(T)>;
    if constexpr (std::floating_point<T>)
        return std::bit_cast<bits>(a) == std::bit_cast<bits>(b);
    else if constexpr (std::ranges::range<T> && !std::equality_comparable<T>)
        return std::ranges::equal(a, b);
    else
        return a == b;
}

template <class... Bytes> constexpr bytes joined(const Bytes &...parts)
{
    bytes whole;
    (whole.insert(whole.end(), std::ranges::begin(parts), std::ranges::end(parts)), ...);
    return whole;
}

// A cut is a copy of its own, so a read behind its end is a read behind the allocation.
constexpr bytes the_first(std::size_t count, const bytes &whole)
{
    return bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(count));
}

// The item in the middle of an array of three, so that a path passes a number to reach it and passes the item
// to reach the last number.
inline constexpr std::size_t place_of_the_second_item = 2;
constexpr bytes between_two_numbers(const bytes &item)
{
    const bytes three = encoded(std::tuple<std::uint8_t, std::uint8_t, std::uint8_t>{1, 2, 3});
    return joined(std::span{three}.first(place_of_the_second_item), item, std::span{three}.last(1));
}

// Every size below `size`. A long item gives only the sizes near its two ends.
constexpr bytes::size_type sizes_near_an_end = 20;
constexpr bool is_a_size_to_try(std::size_t count, std::size_t size)
{
    constexpr std::size_t short_item = 600;
    return size < short_item || count < sizes_near_an_end || size - count < sizes_near_an_end;
}

// The first way that failed, with the count of bytes that it had. No way failed where `way` is null.
struct outcome {
    const char *way = nullptr;
    std::size_t count = 0;
};

// A type that holds a view is read into a cbor::owning only, and each other type into itself. A destination
// is the one of the two that T has, so one table takes both. It moves a copy of the message into a
// cbor::owning. A type that only cbor::schema takes, such as a struct with a std::float16_t, holds no view.
template <class T>
concept is_read_into_itself = requires(const bytes &item, T &value) {
    cbor::structs::decode(item, value);
} || !requires(bytes &item, cbor::owning<T> &value) { cbor::structs::decode(std::move(item), value); };

template <class T> inline constexpr bool is_written = true;
#if defined(__SIZEOF_INT128__)
template <> inline constexpr bool is_written<cbor::bignum> = false;
#endif

template <class T> class destination
{
    std::conditional_t<is_read_into_itself<T>, T, cbor::owning<T>> object{};

  public:
    // No function writes a cbor::bignum, so a destination for one holds none before the read.
    constexpr void hold(const T &before)
    {
        if constexpr (is_read_into_itself<T>)
            object = before;
        else if constexpr (is_written<T>)
            std::ignore = cbor::structs::decode(encoded(before), object);
    }
    template <class Read> constexpr cbor::decode_result fill(const bytes &message, Read read)
    {
        if constexpr (is_read_into_itself<T>)
            return read(message, object);
        else
            return read(bytes{message}, object);
    }
    constexpr const T &value() const
    {
        if constexpr (is_read_into_itself<T>)
            return object;
        else
            return *object;
    }
};

inline constexpr auto structs_decode = [](auto &&message, auto &into) {
    return cbor::structs::decode(std::forward<decltype(message)>(message), into);
};
inline constexpr auto structs_at_path_of_the_second_item = [](auto &&message, auto &into) {
    return cbor::structs::at_path<"$[1]">(std::forward<decltype(message)>(message), into);
};

template <class T> constexpr outcome fault_of_structs(const T &value, const T &before)
{
    const bytes item = encoded(value);
    const bytes one = encoded(std::uint8_t{1});
    bytes behind_another = one;
    const auto grown = cbor::structs::encode(behind_another, value);
    if (behind_another != joined(one, item) || grown.offset != behind_another.size())
        return {"structs::encode into a vector that holds an item", item.size()};
    bytes exact(item.size());
    const auto fitted = cbor::structs::encode(std::span{exact}, value);
    if (!fitted || fitted.offset != item.size() || exact != item)
        return {"structs::encode into an exact fit", item.size()};

    const bytes in_an_array = between_two_numbers(item);
    destination<T> read;
    const auto is_read = [&](const cbor::decode_result &r, std::size_t end) {
        return r && r.offset == end && are_equal(read.value(), value);
    };
    read.hold(before);
    if (!is_read(read.fill(item, structs_decode), item.size()))
        return {"structs::decode", item.size()};
    read.hold(before);
    if (!is_read(read.fill(in_an_array, structs_at_path_of_the_second_item), place_of_the_second_item))
        return {"structs::at_path", in_an_array.size()};
    if constexpr (is_read_into_itself<T>) {
        T from_a_span = before;
        const auto whole = cbor::structs::decode(std::span{item}, from_a_span);
        if (!whole || whole.offset != item.size() || !are_equal(from_a_span, value))
            return {"structs::decode from a span", item.size()};
        from_a_span = before;
        const auto part = cbor::structs::at_path<"$[1]">(std::span{in_an_array}, from_a_span);
        if (!part || part.offset != place_of_the_second_item || !are_equal(from_a_span, value))
            return {"structs::at_path into a span", in_an_array.size()};
    }
    std::uint8_t behind = 0;
    if (!is_a_success(cbor::structs::at_path<"$[2]">(in_an_array, behind)) || behind != 3)
        return {"structs::at_path to the item behind", in_an_array.size()};

    for (std::size_t count = 0; count < item.size(); ++count) {
        if (!is_a_size_to_try(count, item.size()))
            continue;
        const bytes cut = the_first(count, item);
        const bytes cut_array = the_first(place_of_the_second_item + count, in_an_array);
        const auto is_the_end = [&](const cbor::decode_result &r, std::size_t end) {
            return !r && r.ec == errc::unexpected_end && r.offset == end && are_equal(read.value(), T{});
        };
        read.hold(value);
        if (!is_the_end(read.fill(cut, structs_decode), count))
            return {"structs::decode of a cut", count};
        read.hold(value);
        if (!is_the_end(read.fill(cut_array, structs_at_path_of_the_second_item), cut_array.size()))
            return {"structs::at_path of a cut", count};
        const auto passed = cbor::structs::at_path<"$[2]">(cut_array, behind);
        if (passed || passed.ec != errc::unexpected_end)
            return {"structs::at_path behind a cut", count};
        bytes too_small(count);
        if (cbor::structs::encode(std::span{too_small}, value).ec != errc::value_too_large)
            return {"structs::encode into too little room", count};
    }
    return {};
}

// cbor::schema takes a struct with a tag. These two hold the item of a row. In the second one the item has a
// size that depends on its value, and an item of such a size stands behind it.
template <class T> struct holds {
    std::uint8_t before;
    T item;
    std::uint8_t after;
};
template <class T> struct holds_before_a_text {
    std::uint8_t before;
    T item;
    std::string text;
    std::uint8_t after;
};

} // namespace ways
template <class T> struct cbor::describe_members<ways::holds<T>> {
    static constexpr std::uint64_t tag{2001};
};
template <class T> struct cbor::describe_members<ways::holds_before_a_text<T>> {
    static constexpr std::uint64_t tag{2001};
};
namespace ways
{

inline constexpr auto schema_decode = [](auto &&message, auto &into) {
    return cbor::schema::decode(std::forward<decltype(message)>(message), into);
};
inline constexpr auto schema_unverified_decode = [](auto &&message, auto &into) {
    return cbor::schema::unverified_decode(std::forward<decltype(message)>(message), into);
};
template <class Root>
inline constexpr auto schema_at_path_of_the_item = [](auto &&message, auto &into) {
    return cbor::schema::at_path<"$.item", Root>(std::forward<decltype(message)>(message), into);
};
template <class Root>
inline constexpr auto schema_unverified_at_path_of_the_item = [](auto &&message, auto &into) {
    return cbor::schema::unverified_at_path<"$.item", Root>(std::forward<decltype(message)>(message), into);
};

template <class T>
concept schema_takes = requires(bytes &item, const holds<T> &value) { cbor::schema::encode(item, value); } &&
                       (requires(const bytes &item, holds<T> &value) { cbor::schema::decode(item, value); } ||
                        requires(bytes &item, cbor::owning<holds<T>> &value) {
                            cbor::schema::decode(std::move(item), value);
                        });

template <class T>
concept schema_replaces =
    requires(bytes &item, const T &value) { cbor::schema::replace_at_path<"$.item", holds<T>>(item, value); };

template <class T> constexpr auto in_a_struct(const T &value)
{
    if constexpr (schema_replaces<T>)
        return holds<T>{1, value, 3};
    else
        return holds_before_a_text<T>{1, value, "text", 3};
}

// The place of the item in the struct: the head of tag 2001 has three bytes, the head of the array has one
// and the number before the item has two. The number behind the item and a table of two offsets of five bytes
// each stand before an item whose size depends on its value.
template <class T>
inline constexpr std::size_t place_in_the_struct = 3 + 1 + 2 + (schema_replaces<T> ? 0 : 2 + 2 * 5);

template <class T> constexpr outcome fault_of_schema(const T &value, const T &before)
{
    using root = decltype(in_a_struct(value));
    const root holder = in_a_struct(value);
    const bytes item = encoded_by_schema(holder);
    const bytes one = encoded(std::uint8_t{1});
    bytes behind_another = one;
    const auto grown = cbor::schema::encode(behind_another, holder);
    if (behind_another != joined(one, item) || grown.offset != behind_another.size())
        return {"schema::encode into a vector that holds an item", item.size()};
    bytes exact(item.size());
    const auto fitted = cbor::schema::encode(std::span{exact}, holder);
    if (!fitted || fitted.offset != item.size() || exact != item)
        return {"schema::encode into an exact fit", item.size()};

    destination<root> whole;
    const auto the_whole_is_read = [&](const cbor::decode_result &r) {
        const root &found = whole.value();
        bool is_equal = r && r.offset == item.size() && found.before == 1 && found.after == 3 &&
                        are_equal(found.item, value);
        if constexpr (!schema_replaces<T>)
            is_equal = is_equal && found.text == "text";
        return is_equal;
    };
    const bytes longer = joined(item, one);
    whole.hold(in_a_struct(before));
    if (!the_whole_is_read(whole.fill(longer, schema_decode)))
        return {"schema::decode", item.size()};
    whole.hold(in_a_struct(before));
    if (!the_whole_is_read(whole.fill(longer, schema_unverified_decode)))
        return {"schema::unverified_decode", item.size()};
    destination<T> read;
    const auto is_read = [&](const cbor::decode_result &r) {
        return r && r.offset == place_in_the_struct<T> && are_equal(read.value(), value);
    };
    read.hold(before);
    if (!is_read(read.fill(item, schema_at_path_of_the_item<root>)))
        return {"schema::at_path", item.size()};
    read.hold(before);
    if (!is_read(read.fill(item, schema_unverified_at_path_of_the_item<root>)))
        return {"schema::unverified_at_path", item.size()};
    if constexpr (schema_replaces<T>) {
        bytes replaced = encoded_by_schema(in_a_struct(before));
        if (!is_a_success(cbor::schema::replace_at_path<"$.item", root>(replaced, value)) || replaced != item)
            return {"schema::replace_at_path", item.size()};
    }

    for (std::size_t count = 0; count < item.size(); ++count) {
        if (!is_a_size_to_try(count, item.size()))
            continue;
        const auto is_the_end = [&](const cbor::decode_result &r) {
            const root &found = whole.value();
            return !r && r.ec == errc::unexpected_end && found.before == 0 && found.after == 0 &&
                   are_equal(found.item, T{});
        };
        const bytes cut = the_first(count, item);
        whole.hold(holder);
        const auto checked = whole.fill(cut, schema_decode);
        if (!is_the_end(checked) || checked.offset != count)
            return {"schema::decode of a cut", count};
        whole.hold(holder);
        if (!is_the_end(whole.fill(cut, schema_unverified_decode)))
            return {"schema::unverified_decode of a cut", count};
        // A path needs only the bytes up to the end of its item.
        read.hold(value);
        const auto by_path = read.fill(cut, schema_at_path_of_the_item<root>);
        if (!is_read(by_path) && (by_path.ec != errc::unexpected_end || !are_equal(read.value(), T{})))
            return {"schema::at_path of a cut", count};
        read.hold(value);
        const auto trusted = read.fill(cut, schema_unverified_at_path_of_the_item<root>);
        if (!is_read(trusted) && (trusted.ec != errc::unexpected_end || !are_equal(read.value(), T{})))
            return {"schema::unverified_at_path of a cut", count};
        bytes too_small(count);
        if (cbor::schema::encode(std::span{too_small}, holder).ec != errc::value_too_large)
            return {"schema::encode into too little room", count};
    }
    return {};
}

inline void no_way_failed(const outcome &found, const std::source_location &row)
{
    const std::string way = found.way == nullptr ? "" : found.way;
    INFO("the row at line ", row.line(), ", ", found.count, " bytes, in ", std::string{row.function_name()});
    CHECK(way == "");
}

// The three functions of a table. Each one gives the bytes of cbor::structs, and the caller compares them
// with the bytes of a specification where there are some. `before` is what the destination holds at first.
//
// A type that has every way: its size in cbor::schema is fixed.
template <class T>
bytes every_way(const T &value, const std::type_identity_t<T> &before = {},
                std::source_location row = std::source_location::current())
{
    static_assert(schema_replaces<T>);
    no_way_failed(fault_of_structs(value, before), row);
    no_way_failed(fault_of_schema(value, before), row);
    return encoded(value);
}

// The size of the type depends on its value, so cbor::schema::replace_at_path does not take it.
template <class T>
bytes every_way_but_replace(const T &value, const std::type_identity_t<T> &before = {},
                            std::source_location row = std::source_location::current())
{
    static_assert(schema_takes<T> && !schema_replaces<T>);
    no_way_failed(fault_of_structs(value, before), row);
    no_way_failed(fault_of_schema(value, before), row);
    return encoded(value);
}

// The type is no type of cbor::schema, as a struct with no tag and a container of such structs.
template <class T>
bytes every_way_of_structs(const T &value, const std::type_identity_t<T> &before = {},
                           std::source_location row = std::source_location::current())
{
    no_way_failed(fault_of_structs(value, before), row);
    return encoded(value);
}

// The compiler runs the same ways, so a read outside of the bytes or an overflow is no constant expression.
// The value is a copy: with -fsanitize=undefined, g++-15 takes the address of a temporary of a static_assert
// for no constant.
template <class T> constexpr bool holds_at_compile_time(const T &temporary)
{
    const T value = temporary;
    if (fault_of_structs(value, T{}).way != nullptr)
        return false;
    if constexpr (schema_takes<T>)
        return fault_of_schema(value, T{}).way == nullptr;
    return true;
}

// Bytes that no value of T has. Each way of reading gives the code and the place, and empties the value.
template <class T>
void structs_refuse(const bytes &item, errc code, std::size_t place,
                    const std::type_identity_t<T> &before = {},
                    std::source_location row = std::source_location::current())
{
    INFO("the row at line ", row.line(), " in ", std::string{row.function_name()});
    destination<T> read;
    read.hold(before);
    const auto r = read.fill(item, structs_decode);
    CHECK(r.ec == code);
    CHECK(r.offset == place);
    CHECK(are_equal(read.value(), T{}));
    bytes in_an_array = between_two_numbers(item);
    if (code == errc::unexpected_end)
        in_an_array.pop_back();
    read.hold(before);
    const auto by_path = read.fill(in_an_array, structs_at_path_of_the_second_item);
    CHECK(by_path.ec == code);
    CHECK(by_path.offset == place_of_the_second_item + place);
    CHECK(are_equal(read.value(), T{}));
}

// The message of in_a_struct(value), as cbor::schema writes it.
template <class T> constexpr bytes schema_message(const T &value)
{
    return encoded_by_schema(in_a_struct(value));
}

// The item of cbor::schema alone: each head has the width of its type, so it is longer than the item of
// cbor::structs.
template <class T> constexpr bytes schema_item(const T &value)
{
    const bytes message = schema_message(value);
    const std::size_t behind =
        schema_replaces<T> ? 2 : 1 + sizeof(std::uint32_t) + std::string_view{"text"}.size();
    return bytes(message.begin() + place_in_the_struct<T>,
                 message.end() - static_cast<std::ptrdiff_t>(behind));
}

// The bytes of `part` in the place of as many bytes of `whole`.
constexpr bytes changed(bytes whole, std::size_t place, const bytes &part)
{
    std::ranges::copy(part, std::span{whole}.subspan(place, part.size()).begin());
    return whole;
}

// A message that no value of T has. The two checked reads give the code and the place, and empty the value.
// The two unverified reads give `of_unverified`; errc{} says that they take the message, as their
// declarations say.
template <class T>
void schema_refuses(const bytes &message, errc code, std::size_t place, errc of_unverified = errc{},
                    std::source_location row = std::source_location::current())
{
    INFO("the row at line ", row.line(), " in ", std::string{row.function_name()});
    using root = decltype(in_a_struct(T{}));
    destination<root> whole;
    whole.hold(in_a_struct(T{}));
    const auto r = whole.fill(message, schema_decode);
    CHECK(r.ec == code);
    CHECK(r.offset == place);
    CHECK((whole.value().before == 0 && are_equal(whole.value().item, T{})));
    destination<T> read;
    const auto by_path = read.fill(message, schema_at_path_of_the_item<root>);
    CHECK(by_path.ec == code);
    CHECK(by_path.offset == place);
    CHECK(are_equal(read.value(), T{}));
    CHECK(whole.fill(message, schema_unverified_decode).ec == of_unverified);
    CHECK(read.fill(message, schema_unverified_at_path_of_the_item<root>).ec == of_unverified);
}

// Bytes that a peer writes in another way than this library, and that still give the value.
template <class T>
void structs_read(const bytes &item, const T &value,
                  std::source_location row = std::source_location::current())
{
    INFO("the row at line ", row.line(), " in ", std::string{row.function_name()});
    destination<T> read;
    const auto r = read.fill(item, structs_decode);
    CHECK(r);
    CHECK(r.offset == item.size());
    CHECK(are_equal(read.value(), value));
    destination<T> by_path;
    const auto at = by_path.fill(between_two_numbers(item), structs_at_path_of_the_second_item);
    CHECK(at);
    CHECK(are_equal(by_path.value(), value));
}

} // namespace ways

#endif
