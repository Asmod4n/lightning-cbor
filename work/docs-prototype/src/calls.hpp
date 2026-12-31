// The functions of the library that the interpreter knows, and the values that they take. Each call runs the real
// library.
#pragma once

#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include "sensor.hpp"

// The same struct with the tag that cbor::schema needs.
namespace with_a_tag
{
#include "sensor.hpp"
} // namespace with_a_tag
CBOR_DEFINE_TYPE(with_a_tag::sensor, 40100);

namespace interpreter
{

enum class type : std::uint8_t { number, text, texts, sensor, bytes, result, error, date_time, time, period, truth };

// A value of each type. A number, a text and a list of texts stand in the member of `whole` that has their type, so
// a member of a sensor is the same value with another type. A time stands in `clock.local`, and a truth in `whole.id`.
struct value {
    type kind;
    ::sensor whole;
    std::vector<std::byte> message;
    cbor::decode_result result;
    cbor::date_time clock{};
    cbor::local_period between{};
};

using wrong_use = const char *;


// Each letter of `arguments` is one argument: m a message that is read, M one that is written, v any value, V any
// variable that is written, s a sensor, S a sensor that is written, t a text, T a text that is written, D a
// cbor::date_time or a cbor::local_period that is written. A '<' at the start
// stands for a path, and a second one for the struct behind the path.
struct function {
    std::string_view name;
    std::string_view arguments;
    cbor::decode_result (*call)(std::string_view path, value &first, value &second);
};

// Gives the member that has the type of the value to `call`.
template <class F> cbor::decode_result with_the_member(value &v, F call)
{
    switch (v.kind) {
    case type::number:
        return call(v.whole.id);
    case type::text:
        return call(v.whole.name);
    case type::texts:
        return call(v.whole.places);
    case type::sensor:
        return call(v.whole);
    default:
        throw wrong_use{"this type does not compile here"};
    }
}
inline cbor::decode_result as_a_decode_result(cbor::encode_result r) { return {r.offset, r.ec}; }

enum class way_to_read : std::uint8_t { structs, schema, unverified };

template <cbor::path_expression Path, way_to_read way>
cbor::decode_result read_the_member(value &from, value &to)
{
    const auto read = [&](auto &member) {
        if constexpr (way == way_to_read::schema)
            return cbor::schema::at_path<Path, with_a_tag::sensor>(from.message, member);
        else if constexpr (way == way_to_read::unverified)
            return cbor::schema::unverified_at_path<Path, with_a_tag::sensor>(from.message, member);
        else
            return cbor::structs::at_path<Path>(from.message, member);
    };
    constexpr type kind = Path.view() == "$.id"       ? type::number
                          : Path.view() == "$.places" ? type::texts
                                                      : type::text;
    if (to.kind != kind)
        throw wrong_use{"the page reads this path only into the type of the member"};
    if constexpr (kind == type::number)
        return read(to.whole.id);
    else if constexpr (kind == type::texts)
        return read(to.whole.places);
    else
        return read(to.whole.name);
}
// A path is a template argument, so the module holds the paths that it was compiled with: one call for each path and
// each way to read.
struct known_path {
    std::string_view path;
    cbor::decode_result (*read[3])(value &, value &);
};
template <cbor::path_expression Path>
inline constexpr known_path known = {Path.view(),
                                     {read_the_member<Path, way_to_read::structs>, read_the_member<Path, way_to_read::schema>,
                                      read_the_member<Path, way_to_read::unverified>}};
inline constexpr known_path known_paths[] = {known<"$.id">,        known<"$.name">,      known<"$.places">,
                                             known<"$.places[0]">, known<"$.places[1]">, known<"$.places[2]">};

inline cbor::decode_result read_at(way_to_read way, std::string_view path, value &from, value &to)
{
    for (const known_path &p : known_paths)
        if (p.path == path)
            return p.read[static_cast<std::size_t>(way)](from, to);
    throw wrong_use{"the page knows only $.id, $.name, $.places and $.places[0] to [2]; a compiler takes every path"};
}
template <bool is_checked> cbor::decode_result read_the_schema(value &from, value &to)
{
    with_a_tag::sensor s;
    const auto r = is_checked ? cbor::schema::decode(from.message, s) : cbor::schema::unverified_decode(from.message, s);
    to.whole = {s.id, std::move(s.name), std::move(s.places)};
    return r;
}

inline constexpr function functions[] = {
    {"cbor::structs::encode", "Mv",
     [](std::string_view, value &to, value &from) {
         return with_the_member(
             from, [&](const auto &member) { return as_a_decode_result(cbor::structs::encode(to.message, member)); });
     }},
    {"cbor::structs::decode", "mV",
     [](std::string_view, value &from, value &to) {
         return with_the_member(to, [&](auto &member) { return cbor::structs::decode(from.message, member); });
     }},
    {"cbor::structs::at_path", "<mV",
     [](std::string_view path, value &from, value &to) {
         return read_at(way_to_read::structs, path, from, to);
     }},
    {"cbor::schema::encode", "Ms",
     [](std::string_view, value &to, value &from) {
         const with_a_tag::sensor s{from.whole.id, from.whole.name, from.whole.places};
         return as_a_decode_result(cbor::schema::encode(to.message, s));
     }},
    {"cbor::schema::decode", "mS",
     [](std::string_view, value &from, value &to) { return read_the_schema<true>(from, to); }},
    {"cbor::schema::unverified_decode", "mS",
     [](std::string_view, value &from, value &to) { return read_the_schema<false>(from, to); }},
    {"cbor::schema::at_path", "<<mV",
     [](std::string_view path, value &from, value &to) {
         return read_at(way_to_read::schema, path, from, to);
     }},
    {"cbor::schema::unverified_at_path", "<<mV",
     [](std::string_view path, value &from, value &to) {
         return read_at(way_to_read::unverified, path, from, to);
     }},
    {"cbor::schema::replace_at_path", "<<Mv",
     [](std::string_view path, value &to, value &from) {
         if (path != "$.id" || from.kind != type::number)
             throw wrong_use{"only the member id has a fixed size here, and it is a std::uint32_t"};
         return cbor::schema::replace_at_path<"$.id", with_a_tag::sensor>(to.message, std::as_const(from.whole.id));
     }},
    {"cbor::doc_end", "m", [](std::string_view, value &from, value &) { return cbor::doc_end(from.message); }},
    {"cbor::from_chars", "tD",
     [](std::string_view, value &from, value &to) {
         return to.kind == type::period ? cbor::from_chars(from.whole.name, to.between)
                                        : cbor::from_chars(from.whole.name, to.clock);
     }},
    {"cbor::diagnose", "Tm",
     [](std::string_view, value &to, value &from) { return cbor::diagnose(to.whole.name, from.message); }},
};

// Appends each data item of a message as one line of EDN.
inline void append_the_items(std::string &text, std::span<const std::byte> left)
{
    while (!left.empty()) {
        const auto written = cbor::diagnose(text, left);
        if (!written)
            return;
        text += '\n';
        left = left.subspan(written.offset);
    }
}

} // namespace interpreter
