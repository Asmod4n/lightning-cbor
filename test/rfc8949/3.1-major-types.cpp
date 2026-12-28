#include "ways.hpp"

#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace
{

using ways::bytes;
using ways::encoded;
using ways::structs_refuse;

struct one_text {
    std::string b;
    bool operator==(const one_text &) const = default;
};

// Which type takes which kind of item: each type reads the items of its own kinds and refuses every other one
// at its head. A type that took one kind more would give a value that the peer did not send.
template <class T>
void only_the_kinds(std::string_view kinds, const std::vector<std::pair<char, bytes>> &items)
{
    for (const auto &[kind, item] : items) {
        CAPTURE(kind);
        CAPTURE(kinds);
        if (!kinds.contains(kind)) {
            structs_refuse<T>(item, cbor::errc::incorrect_type, 0);
        } else {
            ways::destination<T> read;
            const auto r = read.fill(item, ways::structs_decode);
            CHECK((r || r.ec != cbor::errc::incorrect_type || r.offset != 0));
        }
    }
}

} // namespace

TEST_CASE("each type refuses an item of every other kind at the head of the item")
{
    const std::vector<std::pair<char, bytes>> items{
        {'u', encoded(std::uint8_t{16})},
        {'n', encoded(std::int8_t{-5})},
        {'b', encoded(bytes{std::byte{1}})},
        {'t', encoded(std::string{"a"})},
        {'a', encoded(std::tuple<std::string, std::string, bool>{"a", "b", true})},
        {'m', encoded(std::map<bool, bool>{{true, true}})},
        {'g', encoded(cbor::tagged_item<bool, 1705>{true})},
        {'0', encoded(nullptr)},
        {'?', encoded(true)},
        {'x', encoded(cbor::undefined)},
        {'s', encoded(cbor::simple_value{std::uint8_t{16}})},
        {'l', encoded(cbor::simple_value{std::uint8_t{200}})},
        {'f', encoded(1.5)}};
    only_the_kinds<std::uint8_t>("u", items);
    only_the_kinds<std::int16_t>("un", items);
    only_the_kinds<bool>("?", items);
    only_the_kinds<std::nullptr_t>("0", items);
    only_the_kinds<cbor::undefined_t>("x", items);
    only_the_kinds<cbor::simple_value>("sl", items);
    only_the_kinds<float>("unf", items);
    only_the_kinds<double>("unf", items);
    only_the_kinds<std::string>("t", items);
    only_the_kinds<char32_t>("t", items);
    only_the_kinds<bytes>("b", items);
    only_the_kinds<std::array<std::byte, 1>>("b", items);
    only_the_kinds<std::array<std::byte, 2>>("", items);
    only_the_kinds<std::vector<std::vector<std::string>>>("a", items);
    only_the_kinds<std::vector<double>>("a", items);
    only_the_kinds<std::set<std::string>>("a", items);
    only_the_kinds<std::tuple<bool, bool>>("", items);
    only_the_kinds<std::array<std::string, 2>>("", items);
    only_the_kinds<std::map<std::uint8_t, std::string>>("m", items);
    only_the_kinds<one_text>("m", items);
    only_the_kinds<std::chrono::sys_seconds>("", items);
    only_the_kinds<std::optional<std::uint8_t>>("u0", items);
    only_the_kinds<cbor::tagged_item<std::uint8_t, 1706>>("", items);
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 unsigned_128;
    only_the_kinds<unsigned_128>("u", items);
    only_the_kinds<cbor::bignum>("un", items);
#endif
}
