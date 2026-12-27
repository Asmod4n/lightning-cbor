// A path of cbor::structs::at_path is a query of RFC 9535. It takes one item, several items with one path for
// each, or every item that a wildcard or a slice selects.
#pragma once
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using cbor::errc;
using cbor::structs::at_path;
using ways::bytes;
using ways::encoded;
using ways::the_first;
using texts = std::vector<std::string>;
using map_of_texts = std::map<std::string, std::string>;
using map_of_numbers = std::map<std::int32_t, std::string>;

// The path gives the value at its place: alone, in a std::optional, and beside a path to an item that is not
// there. A cut gives the whole value, or it is the end of the bytes and the value is empty.
template <cbor::path_expression path, class T, class... Index>
constexpr bool gives(const bytes &item, const T &value, std::size_t place, Index... index)
{
    T read{};
    const auto r = at_path<path>(item, read, index...);
    std::optional<T> maybe;
    const auto in_an_optional = at_path<path>(item, maybe, index...);
    if (!r || r.offset != place || read != value || !in_an_optional || in_an_optional.offset != place ||
        maybe != value)
        return false;
    if constexpr (sizeof...(index) == 0) {
        read = T{};
        std::optional<int> absent = 1;
        const auto beside_another = at_path<path, "$.absent">(item, read, absent);
        if (!beside_another || beside_another.offset != place || read != value || absent)
            return false;
    }
    const std::size_t end = place + encoded(value).size();
    for (std::size_t count = 0; count <= item.size(); ++count) {
        read = value;
        const auto of_the_cut = at_path<path>(the_first(count, item), read, index...);
        if (count >= end ? !of_the_cut || read != value
                         : of_the_cut || of_the_cut.ec != errc::unexpected_end || read != T{})
            return false;
    }
    return true;
}

// The path gives the error at its place, and the value is empty. A std::optional takes an item that is not
// there.
template <cbor::path_expression path, class T, class... Index>
bool fails(const bytes &item, const T &before, errc code, std::size_t place, Index... index)
{
    T read = before;
    const auto r = at_path<path>(item, read, index...);
    std::optional<T> maybe = before;
    const auto in_an_optional = at_path<path>(item, maybe, index...);
    bool is_refused = !r && r.ec == code && r.offset == place && read == T{} && !maybe.has_value();
    is_refused = is_refused && in_an_optional.ec == (code == errc::path_not_found ? errc{} : code);
    if constexpr (sizeof...(index) == 0) {
        read = before;
        std::optional<int> absent = 1;
        const auto beside_another = at_path<path, "$.absent">(item, read, absent);
        is_refused = is_refused && beside_another.ec == code && beside_another.offset == place &&
                     read == T{} && !absent;
    }
    return is_refused;
}

// The texts that a path with a wildcard or a slice gives to its function, as owners and as views.
template <cbor::path_expression path> constexpr cbor::decode_result walk(const bytes &item, texts &got)
{
    got.clear();
    return at_path<path>(item, [&got](const std::string &text) { got.push_back(text); });
}
// At every cut the calls before the end of the bytes gave the first of the texts.
template <cbor::path_expression path>
constexpr bool selects(const bytes &item, const texts &expected, std::size_t place = 0)
{
    texts got;
    const auto r = walk<path>(item, got);
    if (!r || r.offset != place || got != expected)
        return false;
    for (std::size_t count = 1; count < item.size(); ++count) {
        const auto of_the_cut = walk<path>(the_first(count, item), got);
        if (of_the_cut ? got != expected
                       : of_the_cut.ec != errc::unexpected_end ||
                             std::ranges::mismatch(expected, got).in2 != got.end())
            return false;
    }
    return true;
}

} // namespace
