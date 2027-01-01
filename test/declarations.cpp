// What the declarations of cbor::structs, cbor::schema and at_path promise. The tests pass when this file
// compiles. A read outside of the bytes, an overflow or a leak is no constant expression, so it does not
// compile either. This file stands beside test.cpp so that both compile at the same time.
#include <cbor/doc_end.hpp>
#include <cbor/owning.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

// This file includes the times after the other headers and test.cpp includes them first, so both orders are
// compiled.
#include <cbor/chrono.hpp>
#include <cbor/ip.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace
{

using cbor::errc;
using bytes = std::vector<std::byte>;

// The names and the texts are short, because the compiler reads this struct once for each bit of its message.
struct wheel {
    std::uint8_t r;
    bool operator==(const wheel &) const = default;
};
struct car {
    std::uint16_t id;
    std::string make;
    std::vector<wheel> w;
    std::optional<std::string> o;
    // The message holds index 0 of two, so one changed bit makes it 2, the first index with no alternative.
    std::variant<std::string, std::uint8_t> v;
    bool operator==(const car &) const = default;
};
struct line {
    std::uint8_t version;
    std::string_view name;
    std::vector<std::string_view> parts;
    bool operator==(const line &) const = default;
};

} // namespace
CBOR_DEFINE_TYPE(wheel, 2500);
CBOR_DEFINE_TYPE(car, 2501);
CBOR_DEFINE_TYPE(line, 2502);
namespace
{

constexpr car a_car()
{
    return {7, "m", {{16}, {17}}, "o", "v"};
}

template <class Encode> constexpr bytes written_by(Encode encode)
{
    bytes written;
    encode(written);
    return written;
}
constexpr bytes by_structs()
{
    return written_by([](bytes &to) { cbor::structs::encode(to, a_car()); });
}
constexpr bytes by_schema()
{
    return written_by([](bytes &to) { cbor::schema::encode(to, a_car()); });
}

constexpr auto structs_decode = [](const bytes &from, car &to) { return cbor::structs::decode(from, to); };
constexpr auto schema_decode = [](const bytes &from, car &to) { return cbor::schema::decode(from, to); };
constexpr auto unverified_decode = [](const bytes &from, car &to) {
    return cbor::schema::unverified_decode(from, to);
};

// What is written is read again, and every cut is an error that leaves T{}.
template <class Decode> constexpr bool reads_the_car(const bytes &message, Decode decode)
{
    car read{};
    const auto whole = decode(message, read);
    if (!whole || whole.offset != message.size() || read != a_car())
        return false;
    for (std::size_t count = 0; count < message.size(); ++count)
        if (decode(bytes(std::from_range, std::span{message}.first(count)), read).ec !=
                errc::unexpected_end ||
            read != car{})
            return false;
    return true;
}
static_assert(reads_the_car(by_structs(), structs_decode));
static_assert(reads_the_car(by_schema(), schema_decode));
static_assert(reads_the_car(by_schema(), unverified_decode));

// A peer can send any byte. With each bit of the message changed, a read stays inside of the bytes, or this
// is no constant expression, and an error leaves T{}. A read with no error has read one whole item of CBOR,
// as doc_end sees it. An unverified read does not look at the heads, so that does not hold for it.
enum class heads { are_verified, are_unverified };
template <heads Heads, class Decode>
constexpr bool is_safe_with_each_changed_bit(const bytes &message, Decode decode)
{
    constexpr unsigned bits_of_a_byte = 8;
    bytes changed = message;
    for (std::byte &one : changed) {
        for (unsigned bit = 0; bit < bits_of_a_byte; ++bit) {
            one ^= std::byte{1} << bit;
            car read = a_car();
            const auto r = decode(changed, read);
            if (!r && read != car{})
                return false;
            if (r && Heads == heads::are_verified) {
                const auto end = cbor::doc_end(changed);
                if (!end || end.offset != r.offset)
                    return false;
            }
            one ^= std::byte{1} << bit;
        }
    }
    return true;
}
static_assert(is_safe_with_each_changed_bit<heads::are_verified>(by_structs(), structs_decode));
static_assert(is_safe_with_each_changed_bit<heads::are_verified>(by_schema(), schema_decode));
static_assert(is_safe_with_each_changed_bit<heads::are_unverified>(by_schema(), unverified_decode));

// Everything that a read makes takes its memory from the allocator of the program. This allocator has no
// memory until the program gives it a count, so memory that goes past it does not compile.
template <class T> struct counting_allocator {
    using value_type = T;
    using propagate_on_container_move_assignment = std::true_type;
    std::size_t *taken = nullptr;
    constexpr counting_allocator() noexcept = default;
    constexpr explicit counting_allocator(std::size_t &count) noexcept : taken{&count} {}
    template <class U>
    constexpr counting_allocator(const counting_allocator<U> &other) noexcept : taken{other.taken}
    {
    }
    constexpr T *allocate(std::size_t count)
    {
        *taken += count * sizeof(T);
        return std::allocator<T>{}.allocate(count);
    }
    constexpr void deallocate(T *place, std::size_t count)
    {
        *taken -= count * sizeof(T);
        std::allocator<T>{}.deallocate(place, count);
    }
    friend constexpr bool operator==(const counting_allocator &, const counting_allocator &) = default;
};
using counted_text = std::basic_string<char, std::char_traits<char>, counting_allocator<char>>;
template <class T> using counted_vector = std::vector<T, counting_allocator<T>>;
struct trip {
    counted_text from;
    std::optional<counted_text> to;
    counted_vector<counted_text> stops;
    std::pair<std::uint8_t, counted_text> note;
};
struct trip_of_std {
    std::string from;
    std::optional<std::string> to;
    std::vector<std::string> stops;
    std::pair<std::uint8_t, std::string> note;
};
// The text is one longer than the longest that a std::string holds without memory.
constexpr std::string_view text_that_takes_memory = "a text of 16 cha";
static_assert(text_that_takes_memory.size() == std::string{}.capacity() + 1);
static_assert([] {
    const std::string text{text_that_takes_memory};
    std::vector<trip_of_std> sent;
    sent.push_back({text, text, {text, text}, {1, text}});
    sent.push_back({text, std::nullopt, {}, {2, text}});
    bytes message;
    cbor::structs::encode(message, sent);
    const auto is_the_text = [&](std::string_view one) { return one == text; };
    std::size_t taken = 0;
    for (std::size_t size = 0; size <= message.size(); ++size) {
        const bytes cut(std::from_range, std::span{message}.first(size));
        counted_vector<trip> trips{counting_allocator<trip>{taken}};
        const auto r = cbor::structs::decode(cut, trips);
        if (size < message.size()) {
            if (r.ec != errc::unexpected_end || !trips.empty())
                return false;
        } else if (r.ec != errc{} || trips.size() != 2 || !is_the_text(*trips.front().to) ||
                   trips.back().to.has_value() || !is_the_text(trips.back().note.second)) {
            return false;
        }
    }
    return taken == 0;
}());

// A struct that the program made keeps the allocators of its members after an error, so the next read stays
// inside of the limit too.
struct note {
    counted_text text;
    counted_vector<counted_text> lines;
};
struct note_of_std {
    std::string text;
    std::vector<std::string> lines;
};
static_assert([] {
    const std::string text{text_that_takes_memory};
    note_of_std sent;
    sent.text = text;
    sent.lines.push_back(text);
    bytes message;
    cbor::structs::encode(message, sent);
    std::size_t taken = 0;
    {
        note read{counted_text{counting_allocator<char>{taken}},
                  counted_vector<counted_text>{counting_allocator<counted_text>{taken}}};
        const bytes cut(std::from_range, std::span{message}.first(message.size() - 1));
        if (cbor::structs::decode(cut, read).ec != errc::unexpected_end || !read.lines.empty())
            return false;
        if (cbor::structs::decode(message, read).ec != errc{} || std::string_view{read.text} != text)
            return false;
    }
    return taken == 0;
}());

// A path reads one member, and a write into too little room is an error.
static_assert([] {
    std::uint8_t of_structs = 0;
    std::uint8_t of_schema = 0;
    return cbor::structs::at_path<"$.w[1].r">(by_structs(), of_structs).ec == errc{} &&
           cbor::schema::at_path<"$.w[1].r", car>(by_schema(), of_schema).ec == errc{} && of_structs == 17 &&
           of_schema == 17;
}());

// A path of the run time gives the result, the place and the value of the same path as a template argument.
// The message of a peer is cut at each place, so both forms also give the same errors.
template <cbor::path_expression Path, class T> constexpr bool gives_the_same_at_run_time(errc of_the_whole)
{
    const bytes message = by_structs();
    for (std::size_t count = 0; count <= message.size(); ++count) {
        const bytes cut(std::from_range, std::span{message}.first(count));
        T of_the_template{};
        T of_the_text{};
        const auto a = cbor::structs::at_path<Path>(cut, of_the_template);
        const auto b = cbor::structs::at_path(cut, of_the_text, Path.view());
        if (a.ec != b.ec || a.offset != b.offset || of_the_template != of_the_text)
            return false;
        if (count == message.size() && b.ec != of_the_whole)
            return false;
    }
    return true;
}
static_assert(gives_the_same_at_run_time<"$", car>(errc{}));
static_assert(gives_the_same_at_run_time<"$.w[1].r", std::uint8_t>(errc{}));
static_assert(gives_the_same_at_run_time<"$ ['w'] [ -1 ] [\"r\"]", std::uint8_t>(errc{}));
static_assert(gives_the_same_at_run_time<"$.w[2].r", std::uint8_t>(errc::path_not_found));
static_assert(gives_the_same_at_run_time<"$.absent", std::optional<std::string>>(errc{}));
static_assert(gives_the_same_at_run_time<"$.make", std::uint8_t>(errc::incorrect_type));

// A name may be written with an escape, and it stays the same name for one path, several paths and a schema.
static_assert([] {
    std::uint8_t of_schema = 0;
    std::uint16_t id = 0;
    std::uint8_t r = 0;
    return cbor::schema::at_path<"$['\\u0077'][1].r", car>(by_schema(), of_schema).ec == errc{} &&
           cbor::structs::at_path<"$['i\\u0064']", "$[\"\\u0077\"][1]['r']">(by_structs(), id, r).ec ==
               errc{} &&
           of_schema == 17 && r == 17;
}());

// A text that is no path is an error with its place in the text, and it empties the value.
constexpr bool is_no_path(std::string_view path, std::size_t place, errc code = errc::not_valid_path)
{
    std::string value = "before";
    const auto r = cbor::structs::at_path(by_structs(), value, path);
    return r.ec == code && r.offset == place && value.empty();
}
static_assert(is_no_path("", 0));
static_assert(is_no_path("make", 0));
static_assert(is_no_path("$make", 1));
static_assert(is_no_path("$.", 2));
static_assert(is_no_path("$.1", 3));
static_assert(is_no_path("$..make", 2));
static_assert(is_no_path("$[", 2));
static_assert(is_no_path("$['make", 7));
static_assert(is_no_path("$['a\\x']", 4));
static_assert(is_no_path("$['a\\", 4));
static_assert(is_no_path("$['a\\\"']", 4));
static_assert(is_no_path("$['a\\u00']", 4));
static_assert(is_no_path("$['a\\u{61}']", 4));
static_assert(is_no_path("$['a\\udc00']", 4));
static_assert(is_no_path("$['a\\ud83d']", 4));
static_assert(is_no_path("$['a\n']", 4));
static_assert(is_no_path("$[1", 3));
static_assert(is_no_path("$[01]", 4));
static_assert(is_no_path("$[-0]", 4));
static_assert(is_no_path("$[?@.r]", 2));
// The selectors that name several items, and the braces, stand in the form with a template argument only.
static_assert(is_no_path("$.w[*]", 3));
static_assert(is_no_path("$.w.*", 3));
static_assert(is_no_path("$.w[0:1]", 3));
static_assert(is_no_path("$.w[{}]", 3));
// An index that no 64-bit number holds does not overflow, and a long path does not write past its room.
static_assert(is_no_path("$[99999999999999999999999999]", 28));
constexpr std::string path_of(std::size_t segments)
{
    std::string path = "$";
    for (std::size_t i = 0; i < segments; ++i)
        path += "[0]";
    return path;
}
// The longest path is read: an index on a map is an integer key, and the message has none.
static_assert([] {
    std::string value;
    return cbor::structs::at_path(by_structs(), value, path_of(32)).ec == errc::path_not_found;
}());
static_assert(is_no_path(path_of(33), path_of(32).size(), errc::nested_too_deep));
static_assert([] {
    std::array<std::byte, 9> too_small{};
    return cbor::structs::encode(too_small, a_car()).ec == errc::value_too_large &&
           cbor::schema::encode(too_small, a_car()).ec == errc::value_too_large;
}());

// A view is read only from a message that is const, or from a view, and it points into the message.
template <class Message, class Value>
concept is_read = requires(Message &&message, Value &value) {
    {
        cbor::structs::decode(std::forward<Message>(message), value)
    } -> std::same_as<const cbor::decode_result>;
};
static_assert(is_read<const bytes &, std::string_view> &&
              is_read<std::span<const std::byte>, std::string_view>);
static_assert(!is_read<bytes &, std::string_view> && !is_read<bytes, std::string_view>);
static_assert(is_read<bytes &, std::string> && is_read<bytes, std::string>);
using any_item = cbor::data_item<std::byte>;
static_assert(is_read<const bytes &, any_item> && is_read<any_item, any_item> && is_read<any_item, car>);
static_assert(!is_read<bytes &, any_item> && !is_read<bytes, any_item>);
// A map with such keys points into the message too.
static_assert(is_read<const bytes &, std::map<any_item, int>> && is_read<const bytes &, std::set<any_item>>);
static_assert(!is_read<bytes &, std::map<any_item, int>> && !is_read<bytes &, std::set<any_item>>);

// A cbor::owning holds a message and the value whose views point into it. A view into memory that is gone is
// no constant expression, so these tests also prove that no view is left behind.
using characters = std::vector<char>;
using owned_line = cbor::owning<line, characters>;
using owned_text = cbor::owning<std::string_view, characters>;
constexpr characters line_by_structs(const line &value)
{
    characters written;
    cbor::structs::encode(written, value);
    return written;
}
constexpr characters line_by_schema(const line &value)
{
    characters written;
    cbor::schema::encode(written, value);
    return written;
}
constexpr line first_line()
{
    return {1, "one", {"a", "b"}};
}
constexpr line second_line()
{
    return {2, "a longer text", {"c"}};
}
template <class Decode>
constexpr bool one_object_takes_one_message_after_the_other(const characters &first, const characters &second,
                                                            Decode decode)
{
    owned_line both{first};
    if (*both != line{} || decode(both).ec != errc{} || *both != first_line())
        return false;
    owned_line moved = std::move(both);
    if (*moved != first_line())
        return false;
    both = std::move(moved);
    if (*both != first_line() || both->name != "one")
        return false;
    both.replace(second);
    if (decode(both).ec != errc{} || *both != second_line())
        return false;
    both.assign(first);
    if (decode(both).ec != errc{} || *both != first_line())
        return false;
    const characters given_back = both.extract();
    return given_back == first && decode(both).ec == errc::unexpected_end && *both == line{};
}
static_assert(one_object_takes_one_message_after_the_other(line_by_structs(first_line()),
                                                           line_by_structs(second_line()),
                                                           [](owned_line &both) {
                                                               return cbor::structs::decode(both);
                                                           }));
static_assert(one_object_takes_one_message_after_the_other(line_by_schema(first_line()),
                                                           line_by_schema(second_line()),
                                                           [](owned_line &both) {
                                                               return cbor::schema::decode(both);
                                                           }));
static_assert(one_object_takes_one_message_after_the_other(line_by_schema(first_line()),
                                                           line_by_schema(second_line()),
                                                           [](owned_line &both) {
                                                               return cbor::schema::unverified_decode(both);
                                                           }));

static_assert([] {
    owned_text of_structs{line_by_structs(first_line())};
    owned_text of_schema{line_by_schema(first_line())};
    return cbor::structs::at_path<"$.name">(of_structs).ec == errc{} && *of_structs == "one" &&
           cbor::structs::at_path<"$.parts[{}]">(of_structs, 1).ec == errc{} && *of_structs == "b" &&
           cbor::structs::at_path(of_structs, "$.parts[0]").ec == errc{} && *of_structs == "a" &&
           cbor::structs::at_path(of_structs, "$.parts[2]").ec == errc::path_not_found &&
           of_structs->empty() && cbor::schema::at_path<"$.name", line>(of_schema).ec == errc{} &&
           *of_schema == "one" &&
           cbor::schema::unverified_at_path<"$.parts[{}]", line>(of_schema, 1).ec == errc{} &&
           *of_schema == "b";
}());

// What would leave a view without its message does not compile.
template <class Owning>
concept gives_its_value = requires(Owning &&both) { *std::forward<Owning>(both); };
template <class Owning>
concept gives_a_member = requires(Owning &&both) { std::forward<Owning>(both).operator->(); };
static_assert(gives_its_value<owned_line &> && gives_its_value<const owned_line &>);
static_assert(!gives_its_value<owned_line> && !gives_a_member<owned_line>);
static_assert(std::same_as<decltype(*std::declval<owned_line &>()), const line &>);
static_assert(!std::is_copy_constructible_v<owned_line> && !std::is_copy_assignable_v<owned_line>);
static_assert(std::is_nothrow_move_constructible_v<owned_line> &&
              std::is_nothrow_move_assignable_v<owned_line>);
template <class Message>
concept holds_a_message = requires { typename cbor::owning<std::string_view, Message>; };
static_assert(holds_a_message<characters> && holds_a_message<bytes>);
static_assert(!holds_a_message<std::string> && !holds_a_message<std::span<const char>>);

// A time is written and read also where its header stands after cbor/structs.hpp.
template <class T> constexpr bool a_time_comes_back(const T &value)
{
    bytes message;
    cbor::structs::encode(message, value);
    std::array<std::byte, 32> room{};
    const auto written = cbor::structs::encode(room, value);
    T read{};
    T read_by_path{};
    return written.ec == errc{} && written.offset == message.size() &&
           cbor::structs::decode(message, read).ec == errc{} && read == value &&
           cbor::structs::at_path<"$">(message, read_by_path).ec == errc{} && read_by_path == value;
}
static_assert(a_time_comes_back(std::chrono::sys_seconds{std::chrono::seconds{1363896240}}));
static_assert(a_time_comes_back(std::chrono::year_month_day{std::chrono::year{2026}, std::chrono::December,
                                                            std::chrono::day{31}}));
static_assert(a_time_comes_back(std::chrono::milliseconds{1500}));
static_assert(a_time_comes_back(std::chrono::sys_time<std::chrono::nanoseconds>{
    std::chrono::nanoseconds{1}}));

// A filter takes values out of a line of text and sees where each one ends. A text that only looks like a
// value is an error, or a filter passes a line that does not fit.
template <class T> constexpr T read_from(std::string_view text, std::size_t count)
{
    T value{};
    const auto r = cbor::from_chars(text, value);
    if (!r || r.offset != count)
        std::unreachable();
    return value;
}
template <class T> constexpr bool is_refused(std::string_view text, errc code = errc::invalid_argument)
{
    T value{};
    const auto r = cbor::from_chars(text, value);
    return !r && r.offset == 0 && r.ec == code && value == T{};
}
template <class T> constexpr bool each_is_refused(std::initializer_list<std::string_view> texts)
{
    return std::ranges::all_of(texts, [](std::string_view text) { return is_refused<T>(text); });
}
template <class... Octets> constexpr cbor::ip_address address(Octets... octets)
{
    return cbor::ip_address{std::array{static_cast<std::byte>(octets)...}};
}
static_assert(read_from<cbor::ip_address>("192.0.2.7:80", 9) == address(192, 0, 2, 7));
static_assert(read_from<cbor::ip_address>("192.0.2.7.", 9) == address(192, 0, 2, 7));
static_assert(read_from<cbor::ip_address>("192.0.2.0/24", 9) == address(192, 0, 2, 0));
static_assert(read_from<cbor::ip_address>("fe80::1%eth0", 7) ==
              address(0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1));
static_assert(read_from<cbor::ip_address>("fe80::1: up", 7) == read_from<cbor::ip_address>("FE80:0::1", 9));
static_assert(read_from<cbor::ip_address>("2001:db8::1]:443", 11) ==
              read_from<cbor::ip_address>("2001:db8:0:0:0:0:0:1", 20));
static_assert(read_from<cbor::ip_address>("::ffff:192.0.2.1.", 16).is_v6());
static_assert(each_is_refused<cbor::ip_address>({"", "192.0.2", "192.0.2.256", "192.0.2.07", "1.2.3.4.5",
                                                 "192.0.2.7a", "192.0.2.7_", " 192.0.2.7",
                                                 "[2001:db8::1]:443", "1:2:3", "05:00:00",
                                                 "1:2:3:4:5:6:7:8:9", "1::2::3", "::12345", "::error",
                                                 "::1.2.3.4.5", "1:2:3:4:5:6:7::8:9"}));
static_assert(address(9, 0, 0, 0) < address(10, 0, 0, 0) &&
              address(255, 255, 255, 255) < read_from<cbor::ip_address>("::", 2));

constexpr auto a_network = read_from<cbor::ip_network>("192.0.2.0/24 ", 12);
static_assert(a_network == cbor::ip_network{address(192, 0, 2, 0), 24});
static_assert(a_network.contains(address(192, 0, 2, 0)) && a_network.contains(address(192, 0, 2, 255)) &&
              !a_network.contains(address(192, 0, 1, 255)) && !a_network.contains(address(192, 0, 3, 0)) &&
              !a_network.contains(read_from<cbor::ip_address>("::ffff:192.0.2.1", 16)));
constexpr auto a_network_with_a_prefix_inside_of_an_octet =
    read_from<cbor::ip_network>("2001:db8:1230::/44", 18);
static_assert(
    a_network_with_a_prefix_inside_of_an_octet.contains(read_from<cbor::ip_address>("2001:db8:123f::1",
                                                                                    16)) &&
    !a_network_with_a_prefix_inside_of_an_octet.contains(read_from<cbor::ip_address>("2001:db8:1240::1",
                                                                                     16)));
static_assert(read_from<cbor::ip_network>("0.0.0.0/0", 9).contains(address(1, 2, 3, 4)));
// An address alone is the network of this one address. A network that nothing filled lets nothing through but
// 0.0.0.0, so an error that a program forgets does not open a filter.
static_assert(read_from<cbor::ip_network>("192.0.2.7/index", 9) == cbor::ip_network{address(192, 0, 2, 7)});
static_assert(!cbor::ip_network{address(192, 0, 2, 7)}.contains(address(192, 0, 2, 6)));
static_assert(!cbor::ip_network{}.contains(address(192, 0, 2, 7)));
static_assert(each_is_refused<cbor::ip_network>({"192.0.2.7/24", "192.0.2.0/33", "192.0.2.0/024",
                                                 "192.0.2.0/24a", "192.0.2.0/24.5", "::/129", "::/1000",
                                                 "2001:db8::/28"}));
template <std::uint8_t Length>
concept is_a_network =
    requires { typename std::bool_constant<cbor::ip_network{address(192, 0, 2, 0), Length}.contains({})>; };
static_assert(is_a_network<23> && is_a_network<32> && !is_a_network<22> && !is_a_network<33>);

using std::chrono::nanoseconds;
constexpr nanoseconds of_the_day(const cbor::date_time &time)
{
    return time.local - std::chrono::floor<std::chrono::days>(time.local);
}
using namespace std::chrono_literals;
constexpr auto a_time = read_from<cbor::date_time>("2026-12-17T05:00:00.123456789+01:00 GET", 35);
static_assert(of_the_day(a_time) == 5h + 123456789ns && a_time.offset == 60min);
static_assert(a_time.get_sys_time() ==
              read_from<cbor::date_time>("2026-12-17T04:00:00.123456789Z", 30).get_sys_time());
// What logs write: a blank, a comma, no seconds, a short offset, and no offset, which gives no time in UTC.
static_assert(read_from<cbor::date_time>("2026-12-17 05:00:00,123456789+0100", 34) == a_time);
static_assert(read_from<cbor::date_time>("2026-12-17 05:00:00.123456789+01", 32) == a_time);
static_assert(read_from<cbor::date_time>("2026-12-17 05:00, up", 16) ==
              read_from<cbor::date_time>("2026-12-17T05:00:00. The", 19));
static_assert(!read_from<cbor::date_time>("2026-12-17T05:00:00", 19).get_sys_time());
static_assert(!read_from<cbor::date_time>("2026-12-17T05:00:00 +01:00", 19).offset);
static_assert(read_from<cbor::date_time>("1990-12-31T15:59:60-08:00", 25).get_sys_time() ==
              read_from<cbor::date_time>("1991-01-01T00:00:00Z", 20).get_sys_time());
static_assert(read_from<cbor::date_time>("2026-12-17T05:00:00.1234567890Z", 31).local ==
              read_from<cbor::date_time>("2026-12-17T05:00:00.123456789", 29).local);
static_assert(is_refused<cbor::date_time>("2026-12-17T05:00:00.1234567891Z", errc::result_out_of_range));
static_assert(is_refused<cbor::date_time>("9999-12-31T23:59:59Z", errc::result_out_of_range));
static_assert(each_is_refused<cbor::date_time>(
    {"", "2026-12-17", "2026-02-29T05:00:00", "2026-12-17T24:00:00", "2026-12-17T05:60:00", "2026-12-17T05",
     "2026-12-17T05:00:0", "2026-12-17T05:00:61", "2026-12-17T05:00:60Z", "2026-12-17T05:00:00Zulu",
     "2026-12-17T05:00:00+24:00", "2026-12-17T05:00:00+1", "2026-12-17T05:00:001", "2026-12-17  05:00:00",
     " 2026-12-17T05:00:00", "26-12-17T05:00:00", "2026-12-17T05:00.5Z", "2026-12-17 05:00,5"}));
// A colon behind a time belongs to the line, also behind an offset with no minutes.
static_assert(read_from<cbor::date_time>("2026-12-17T05:00:00.123456789+01: up", 32) == a_time);
// With no offset nothing says whether a second leaps, so the second 60 is taken.
static_assert(read_from<cbor::date_time>("1990-12-31T15:59:60", 19) ==
              read_from<cbor::date_time>("1990-12-31T16:00:00", 19));
// An offset of a program is not checked by a read, and the time at the end of the range has no place for it.
static_assert(!cbor::date_time{{}, 24h}.get_sys_time() && !cbor::date_time{{}, -24h}.get_sys_time());
static_assert(!cbor::date_time{std::chrono::local_time<nanoseconds>::max(), -1min}.get_sys_time() &&
              !cbor::date_time{std::chrono::local_time<nanoseconds>::min(), 1min}.get_sys_time());

// All lines of a day between two times.
constexpr auto a_quarter = read_from<cbor::local_period>("2026-12-17T05:00/2026-12-17T05:15", 33);
constexpr bool is_in_the_quarter(std::string_view line)
{
    return a_quarter.contains(read_from<cbor::date_time>(line, line.size()).local);
}
static_assert(is_in_the_quarter("2026-12-17 05:00:00") && is_in_the_quarter("2026-12-17 05:14:59.999999999"));
static_assert(!is_in_the_quarter("2026-12-17 05:15:00") && !is_in_the_quarter("2026-12-18 05:10:00"));
static_assert(!is_in_the_quarter("2026-12-17 04:59:59.999999999"));
constexpr auto a_period = read_from<cbor::period>("2026-12-17T05:00:00Z/2026-12-17T06:15:00+01:00 ", 46);
static_assert(a_period.end - a_period.start == 15min);
static_assert(read_from<cbor::period>("2026-12-17T05:00:00Z/PT15M", 26) == a_period &&
              read_from<cbor::period>("PT15M/2026-12-17T05:15:00Z", 26) == a_period);
static_assert(read_from<cbor::local_period>("2026-12-17T00:00/P1W2DT3H4M5S", 29).end -
                  read_from<cbor::local_period>("2026-12-17T00:00/P0D", 20).start ==
              std::chrono::days{9} + 3h + 4min + 5s);
static_assert(!cbor::period{}.contains({}));
static_assert(each_is_refused<cbor::period>(
    {"", "2026-12-17T05:00:00Z", "2026-12-17T05:00:00Z/", "2026-12-17T05:00:00Z/P", "2026-12-17T05:00:00Z/PT",
     "2026-12-17T05:00:00Z/P1DT", "2026-12-17T05:00:00Z/P1M", "2026-12-17T05:00:00Z/P1Y", "PT1H/PT1H",
     "2026-12-17T05:00:00Z/PT1S1M", "2026-12-17T05:00:00/2026-12-17T05:15:00",
     "2026-12-17T05:00:00Z/2026-12-17T04:00:00Z"}));
static_assert(each_is_refused<cbor::local_period>({"2026-12-17T05:00:00Z/PT15M"}));
static_assert(is_refused<cbor::period>("2261-12-17T05:00:00Z/P999D", errc::result_out_of_range) &&
              is_refused<cbor::period>("2026-12-17T05:00:00Z/P4000000000W", errc::result_out_of_range) &&
              is_refused<cbor::period>("1970-01-01T00:00Z/PT99999999999999999999S",
                                       errc::result_out_of_range));
static_assert(read_from<cbor::period>("1970-01-01T00:00Z/PT5000000000S", 31).end.time_since_epoch() ==
              std::chrono::seconds{5'000'000'000});

// Each of them stands in a message like any other type.
static_assert(a_time_comes_back(address(192, 0, 2, 7)) &&
              a_time_comes_back(read_from<cbor::ip_address>("::1", 3)));
static_assert(a_time_comes_back(a_network) && a_time_comes_back(cbor::ip_network{}) &&
              a_time_comes_back(a_period));
static_assert(a_time_comes_back(read_from<cbor::ip_network>("::/0", 4)));

// The tags 28 and 29 of shared values have an error of their own. The head of tag 27 with one or two added to
// its last byte is their head.
constexpr errc error_of_the_tag_after_27(unsigned after_27)
{
    bytes item;
    cbor::structs::encode(item, cbor::tagged_item<std::uint8_t, 27>{0});
    std::byte &number = *std::ranges::prev(item.end(), 2);
    number = static_cast<std::byte>(std::to_integer<unsigned>(number) + after_27);
    std::uint8_t read = 0;
    return cbor::structs::decode(item, read).ec;
}
static_assert(error_of_the_tag_after_27(0) == errc::incorrect_type);
static_assert(error_of_the_tag_after_27(1) == errc::shared_value_not_supported);
static_assert(error_of_the_tag_after_27(2) == errc::shared_value_not_supported);

} // namespace
