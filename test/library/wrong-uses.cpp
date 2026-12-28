// A call that the library does not declare for its arguments is no valid expression. Each wrong form stands
// here beside the form that is allowed. A use that a static_assert refuses stops the compiler, so it has a
// file in test/does_not_compile.
#include "ways.hpp"

#include <chrono>
#include <deque>
#include <list>
#include <map>
#include <memory_resource>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>

namespace
{

using ways::bytes;

enum with_no_fixed_type { red, green };
enum class over_a_character : char { a = 'a' };
enum class over_a_byte : std::uint8_t { a = 1 };

struct engine {
    std::uint32_t cc;
};
struct named {
    std::string_view name;
};
struct row {
    std::vector<std::uint32_t> numbers;
    std::vector<engine> engines;
    std::list<engine> chain;
    std::vector<std::string> names;
    std::array<engine, 2> two;
    std::array<std::uint16_t, 3> three;
    std::array<std::byte, 8> key;
    std::chrono::milliseconds lap;
    engine motor;
};
template <class T> struct with {
    T member;
};

} // namespace
CBOR_DEFINE_TYPE(engine, 2501);
CBOR_DEFINE_TYPE(named, 2502);
CBOR_DEFINE_TYPE(row, 2503);
template <class T> struct cbor::describe_members<with<T>> {
    static constexpr std::uint64_t tag{2504};
};
namespace
{

// The write and the read of a type, in both forms.
template <class T>
concept structs_takes = requires(bytes &item, T &value) {
    cbor::structs::encode(item, value);
    cbor::structs::decode(item, value);
};
template <class T>
concept structs_takes_a_half = requires(bytes &item, const T &value) {
    cbor::structs::encode(item, value);
} || requires(const bytes &item, T &value) { cbor::structs::decode(item, value); };
template <class T>
concept schema_takes_a_half =
    requires(bytes &item, const with<T> &value) { cbor::schema::encode(item, value); } ||
    requires(const bytes &item, with<T> &value) { cbor::schema::decode(item, value); } ||
    requires(const bytes &item, with<T> &value) { cbor::schema::unverified_decode(item, value); };
template <class T> constexpr bool is_refused = !structs_takes_a_half<T> && !schema_takes_a_half<T>;

using no_item = const std::uint32_t *;
using minutes = std::chrono::sys_time<std::chrono::minutes>;
using steady = std::chrono::time_point<std::chrono::steady_clock, std::chrono::milliseconds>;
using narrow_duration = std::chrono::duration<std::int32_t, std::milli>;
using ignored = std::remove_cvref_t<decltype(std::ignore)>;

static_assert(structs_takes<std::uint8_t> && structs_takes<char32_t> && structs_takes<over_a_byte>);
static_assert(is_refused<std::byte> && is_refused<char> && is_refused<over_a_character> &&
              is_refused<with_no_fixed_type>);
static_assert(structs_takes<std::vector<std::uint32_t>> && is_refused<std::vector<no_item>>);
static_assert(structs_takes<std::array<std::uint32_t, 2>> && is_refused<std::array<no_item, 2>>);
static_assert(structs_takes<std::set<std::uint32_t>> && is_refused<std::set<no_item>> &&
              is_refused<std::set<double>>);
static_assert(!structs_takes_a_half<std::set<bool>>);
static_assert(structs_takes<std::map<std::uint64_t, std::uint32_t>> &&
              is_refused<std::map<std::string, no_item>>);
static_assert(is_refused<std::map<double, std::uint32_t>>);
static_assert(structs_takes<std::tuple<bool, std::uint32_t>> && is_refused<std::tuple<bool, no_item>>);
static_assert(is_refused<std::tuple<const std::uint32_t, bool>> &&
              is_refused<std::tuple<const std::uint32_t &, bool>>);
static_assert(!structs_takes_a_half<std::tuple<std::uint32_t, ignored>>);
static_assert(structs_takes<std::optional<std::uint8_t>> && is_refused<std::optional<no_item>>);
static_assert(is_refused<std::optional<std::nullptr_t>> &&
              is_refused<std::optional<std::optional<std::uint8_t>>>);
static_assert(structs_takes<std::deque<std::uint8_t>> && is_refused<std::deque<bool>> &&
              is_refused<std::vector<bool>>);
static_assert(structs_takes<std::chrono::milliseconds> && is_refused<narrow_duration>);
static_assert(structs_takes<std::chrono::sys_time<std::chrono::milliseconds>> && is_refused<minutes> &&
              is_refused<steady>);
static_assert(is_refused<std::span<const std::byte, 4>>);
#if defined(__SIZEOF_INT128__)
__extension__ typedef unsigned __int128 unsigned_128;
static_assert(structs_takes<unsigned_128> && is_refused<std::map<unsigned_128, std::uint32_t>>);
template <class... Arguments>
concept makes_a_bignum = requires(Arguments... arguments) { cbor::bignum{arguments...}; };
static_assert(makes_a_bignum<> && !makes_a_bignum<cbor::unsigned_bignum>);
#endif

// These types of cbor::structs have no form in cbor::schema.
static_assert(schema_takes_a_half<std::uint32_t> && !schema_takes_a_half<char32_t>);
static_assert(schema_takes_a_half<std::nullptr_t> && !schema_takes_a_half<cbor::undefined_t>);
static_assert(!schema_takes_a_half<std::tuple<std::uint8_t, cbor::undefined_t>>);
static_assert(!schema_takes_a_half<std::vector<cbor::undefined_t>> &&
              !schema_takes_a_half<std::optional<cbor::undefined_t>>);
static_assert(!schema_takes_a_half<std::variant<cbor::undefined_t, std::uint8_t>> &&
              !schema_takes_a_half<cbor::simple_value>);
static_assert(schema_takes_a_half<std::vector<std::byte>> && !schema_takes_a_half<std::list<std::byte>>);
template <class T>
concept schema_writes = requires(bytes &item, const with<T> &value) { cbor::schema::encode(item, value); };
static_assert(schema_writes<std::span<const double>> && !schema_writes<std::span<double>>);

template <class Destination>
concept is_a_destination =
    requires(Destination &&to) { cbor::structs::encode(std::forward<Destination>(to), std::uint32_t{1}); };
static_assert(is_a_destination<std::array<std::byte, 9> &> && is_a_destination<std::array<char, 9> &> &&
              is_a_destination<bytes &>);
static_assert(!is_a_destination<const std::array<std::byte, 9> &> &&
              !is_a_destination<std::array<std::byte, 9>>);
static_assert(!is_a_destination<bytes> && !is_a_destination<std::string &> &&
              !is_a_destination<std::deque<std::byte> &>);

// A view points into the message, so each way of reading fills a value with a view only inside of a
// cbor::owning, and only from a message that moves in.
template <class V, class Bytes>
concept structs_reads =
    requires(Bytes &&item, V &value) { cbor::structs::decode(std::forward<Bytes>(item), value); };
template <class V, class Bytes>
concept a_path_reads =
    requires(Bytes &&item, V &value) { cbor::structs::at_path<"$[0]">(std::forward<Bytes>(item), value); };
template <class V, class Bytes>
concept several_paths_read = requires(Bytes &&item, bool &first, V &value) {
    cbor::structs::at_path<"$.id", "$.text">(std::forward<Bytes>(item), first, value);
};
template <class V, class Bytes>
concept a_walk_reads = requires(Bytes &&item, void (*each)(V)) {
    cbor::structs::at_path<"$[*]">(std::forward<Bytes>(item), each);
};
template <class V, class Bytes>
concept fields_read = requires(Bytes &&item, void (*each)(V, bool)) {
    cbor::structs::at_path<"$[*]", "$.a", "$.b">(std::forward<Bytes>(item), each);
};
template <class V, class Bytes>
concept schema_reads =
    requires(Bytes &&item, with<V> &value) { cbor::schema::decode(std::forward<Bytes>(item), value); };
template <class V, class Bytes>
concept schema_reads_unverified = requires(Bytes &&item, with<V> &value) {
    cbor::schema::unverified_decode(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept a_path_of_schema_reads = requires(Bytes &&item, V &value) {
    cbor::schema::at_path<"$.member", with<V>>(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept an_unverified_path_reads = requires(Bytes &&item, V &value) {
    cbor::schema::unverified_at_path<"$.member", with<V>>(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept a_walk_of_schema_reads = requires(Bytes &&item, void (*each)(V)) {
    cbor::schema::at_path<"$.names[*]", row>(std::forward<Bytes>(item), each);
};
template <class V, class Bytes>
constexpr int ways_of_structs =
    structs_reads<V, Bytes> + a_path_reads<V, Bytes> + several_paths_read<V, Bytes>;
template <class V, class Bytes>
constexpr int ways_of_schema = schema_reads<V, Bytes> + schema_reads_unverified<V, Bytes> +
                               a_path_of_schema_reads<V, Bytes> + an_unverified_path_reads<V, Bytes>;
template <class Bytes>
constexpr int walks = a_walk_reads<std::string_view, Bytes> + fields_read<std::string_view, Bytes> +
                      a_walk_of_schema_reads<std::string_view, Bytes>;
template <class V, class Bytes>
concept several_paths_fill_an_owning = requires(Bytes &&item, cbor::owning<std::tuple<bool, V>> &both) {
    cbor::structs::at_path<"$.id", "$.text">(std::forward<Bytes>(item), both);
};
template <class V, class Bytes>
concept schema_fills_an_owning = requires(Bytes &&item, cbor::owning<with<V>> &value) {
    cbor::schema::decode(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept schema_fills_an_owning_unverified = requires(Bytes &&item, cbor::owning<with<V>> &value) {
    cbor::schema::unverified_decode(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept a_path_of_schema_fills_an_owning = requires(Bytes &&item, cbor::owning<V> &value) {
    cbor::schema::at_path<"$.member", with<V>>(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
concept an_unverified_path_fills_an_owning = requires(Bytes &&item, cbor::owning<V> &value) {
    cbor::schema::unverified_at_path<"$.member", with<V>>(std::forward<Bytes>(item), value);
};
template <class V, class Bytes>
constexpr int ways_of_structs_into_an_owning =
    structs_reads<cbor::owning<V>, Bytes> + a_path_reads<cbor::owning<V>, Bytes> +
    several_paths_fill_an_owning<V, Bytes>;
template <class V, class Bytes>
constexpr int ways_of_schema_into_an_owning =
    schema_fills_an_owning<V, Bytes> + schema_fills_an_owning_unverified<V, Bytes> +
    a_path_of_schema_fills_an_owning<V, Bytes> + an_unverified_path_fills_an_owning<V, Bytes>;
template <class V, class Bytes>
constexpr int ways_of_structs_with_and_without_an_owning =
    ways_of_structs<V, Bytes> + ways_of_structs_into_an_owning<V, Bytes>;
template <class V, class Bytes>
constexpr int ways_of_schema_with_and_without_an_owning =
    ways_of_schema<V, Bytes> + ways_of_schema_into_an_owning<V, Bytes>;
template <class V> constexpr bool structs_reads_it_only_into_an_owning()
{
    return ways_of_structs_into_an_owning<V, bytes> == 3 && ways_of_structs<V, bytes> == 0 &&
           ways_of_structs_with_and_without_an_owning<V, const bytes &> == 0 &&
           ways_of_structs_with_and_without_an_owning<V, bytes &> == 0 &&
           ways_of_structs_with_and_without_an_owning<V, const bytes> == 0 &&
           ways_of_structs_with_and_without_an_owning<V, std::span<const std::byte>> == 0 &&
           ways_of_structs_with_and_without_an_owning<V, std::vector<char>> == 0;
}
template <class V> constexpr bool schema_reads_it_only_into_an_owning()
{
    return ways_of_schema_into_an_owning<V, bytes> == 4 && ways_of_schema<V, bytes> == 0 &&
           ways_of_schema_with_and_without_an_owning<V, const bytes &> == 0 &&
           ways_of_schema_with_and_without_an_owning<V, bytes &> == 0 &&
           ways_of_schema_with_and_without_an_owning<V, const bytes> == 0 &&
           ways_of_schema_with_and_without_an_owning<V, std::span<const std::byte>> == 0 &&
           ways_of_schema_with_and_without_an_owning<V, std::vector<char>> == 0;
}
template <class V> constexpr bool is_read_only_into_an_owning()
{
    return structs_reads_it_only_into_an_owning<V>() && schema_reads_it_only_into_an_owning<V>();
}
static_assert(ways_of_structs<std::string, bytes> == 3 && ways_of_schema<std::string, bytes> == 4);
static_assert(ways_of_structs_into_an_owning<std::string, bytes> == 3 &&
              ways_of_schema_into_an_owning<std::string, bytes> == 4);
// A struct of a fixed size holds no view, and code for any type reads it into an owning too.
static_assert(ways_of_schema_into_an_owning<std::uint32_t, bytes> == 4);
static_assert(is_read_only_into_an_owning<std::string_view>() &&
              is_read_only_into_an_owning<std::span<const std::byte>>());
static_assert(is_read_only_into_an_owning<named>() && is_read_only_into_an_owning<std::vector<named>>());
static_assert(is_read_only_into_an_owning<std::optional<std::string_view>>());
static_assert(is_read_only_into_an_owning<std::variant<std::uint8_t, std::string_view>>());
static_assert(is_read_only_into_an_owning<std::pair<bool, std::string_view>>());
static_assert(is_read_only_into_an_owning<std::array<std::string_view, 2>>());
static_assert(is_read_only_into_an_owning<std::map<std::uint8_t, std::string_view>>());
static_assert(is_read_only_into_an_owning<std::set<std::string_view>>());
static_assert(is_read_only_into_an_owning<std::vector<std::tuple<bool, std::string_view>>>());
// cbor::schema takes each type with the interface of a set, and its keys can be views too.
template <class Key> struct set_of_the_program {
    using key_type = Key;
    using value_type = Key;
    std::set<Key> keys;
    auto insert(Key key) { return keys.insert(std::move(key)); }
    void clear() { keys.clear(); }
    auto size() const { return keys.size(); }
    auto begin() const { return keys.begin(); }
    auto end() const { return keys.end(); }
};
static_assert(schema_reads_it_only_into_an_owning<set_of_the_program<std::string_view>>());
static_assert(ways_of_schema<set_of_the_program<std::string>, const bytes &> == 4);
// A walk gives each view to a function, and the view is valid during the call only.
static_assert(walks<const bytes &> == 3 && walks<bytes> == 0 && walks<const bytes> == 0);
// A cbor::schema::view points into the message too. What it gives points to the view, so a view that is a
// temporary gives nothing, and a view has no copy. No struct holds one, and it is not written.
template <class Value, class Bytes>
concept schema_binds = requires(Bytes &&item, Value &value) {
    cbor::schema::decode(std::forward<Bytes>(item), value);
} || requires(Bytes &&item, Value &value) {
    cbor::schema::unverified_decode(std::forward<Bytes>(item), value);
};
using view_of_a_text = cbor::schema::view<with<std::string>>;
static_assert(schema_binds<cbor::owning<view_of_a_text>, bytes>);
static_assert(!schema_binds<cbor::owning<view_of_a_text>, const bytes &> &&
              !schema_binds<cbor::owning<view_of_a_text>, const bytes> &&
              !schema_binds<cbor::owning<view_of_a_text>, std::span<const std::byte>>);
static_assert(!schema_binds<view_of_a_text, const bytes &> && !schema_binds<view_of_a_text, bytes> &&
              !schema_binds<view_of_a_text, std::span<const std::byte>>);
template <class View>
concept gives_a_member =
    requires(View &&value) { std::forward<View>(value).template get<&with<std::string>::member>(); };
static_assert(gives_a_member<cbor::schema::view<with<std::string>> &>);
static_assert(!gives_a_member<cbor::schema::view<with<std::string>>>);
static_assert(!std::copyable<cbor::schema::view<with<std::string>>> &&
              !std::movable<cbor::schema::view<with<std::string>>>);
static_assert(!schema_takes_a_half<cbor::schema::view<with<std::string>>>);
#if defined(__SIZEOF_INT128__)
static_assert(structs_reads_it_only_into_an_owning<cbor::bignum>());
#endif

// Only the object that a call fills or changes is an argument without const. So a const destination does not
// compile, and a const message is read.
static_assert(ways_of_structs<const std::string, const bytes &> == 0 &&
              ways_of_schema<const std::string, const bytes &> == 0);
static_assert(!is_a_destination<const bytes &>);
// A result says what happened, so nothing writes to it.
static_assert(std::is_const_v<decltype(cbor::structs::decode(std::declval<const bytes &>(),
                                                             std::declval<std::string &>()))>);
static_assert(std::is_const_v<decltype(cbor::structs::decode(
                  std::declval<bytes>(), std::declval<cbor::owning<std::string_view> &>()))>);
static_assert(std::is_const_v<decltype(cbor::structs::encode(std::declval<bytes &>(),
                                                             std::declval<const std::uint32_t &>()))>);

// A result and an object that owns its bytes are asked while they have a name.
template <class T>
concept is_asked = requires(T &&object) { *std::forward<T>(object); };
template <class T>
concept is_tested = requires(T &&result) { !std::forward<T>(result); };
template <class T>
concept gives_its_value = requires(T &&object) { std::forward<T>(object).value(); };
using owning_a_text = cbor::owning<std::string_view, std::vector<char>>;
static_assert(is_asked<const owning_a_text &> && !is_asked<owning_a_text>);
static_assert(is_tested<cbor::decode_result &> && !is_tested<cbor::decode_result>);
#if defined(__SIZEOF_INT128__)
static_assert(gives_its_value<const cbor::bignum &> && !gives_its_value<cbor::bignum>);
#endif
// A move between two memory resources copies the bytes, and the view would point into the other object.
static_assert(std::is_move_assignable_v<cbor::owning<std::string_view, bytes>>);
static_assert(!std::is_move_assignable_v<cbor::owning<std::string_view, std::pmr::vector<std::byte>>>);

// A path is a query of RFC 9535 with names, indices, one wildcard or one slice in each bracket, and `{}`.
template <std::size_t N> struct text {
    char characters[N];
    consteval text(const char (&from)[N]) { std::ranges::copy(from, characters); }
};
template <text path, class... Index>
concept is_a_path = requires(const bytes &item, std::uint32_t &value, Index... index) {
    cbor::structs::at_path<cbor::path_expression{path.characters}>(item, value, index...);
};
template <text path, class Function>
concept is_a_walk = requires(const bytes &item, Function &each) {
    cbor::structs::at_path<cbor::path_expression{path.characters}>(item, each);
};
using takes_a_number = void (*)(std::uint32_t);
static_assert(is_a_path<"$"> && is_a_path<"$.a.b[0]['c']"> && is_a_path<"$[9007199254740991]">);
static_assert(!is_a_path<".a"> && !is_a_path<"$a"> && !is_a_path<"$.a."> && !is_a_path<"$..a"> &&
              !is_a_path<"$[?@.a]">);
static_assert(!is_a_path<"$[0,1]"> && !is_a_path<"$["> && !is_a_path<"$[1"> && !is_a_path<"$['a"> &&
              !is_a_path<"$['a\\'b']">);
static_assert(!is_a_path<"$[9007199254740992]"> && !is_a_path<"$[01]"> && !is_a_path<"$[{0}]", int>);
static_assert(is_a_walk<"$[1:5:2]", takes_a_number> && !is_a_walk<"$[5:1:-2]", takes_a_number>);
// A path with a selector takes a function whose parameter has one type, and each other path takes a value.
static_assert(is_a_walk<"$.a[*].b", takes_a_number> && !is_a_walk<"$.a[0].b", takes_a_number> &&
              !is_a_path<"$.a[*].b">);
constexpr auto generic = [](auto) {};
static_assert(!is_a_walk<"$[*]", decltype(generic)>);
// There is one index for each pair of braces, and it is an integer.
static_assert(is_a_path<"$[{}]", int> && is_a_path<"$[{}][{}]", std::uint64_t, std::int8_t>);
static_assert(!is_a_path<"$[{}]"> && !is_a_path<"$[{}]", int, int> && !is_a_path<"$[0]", int>);
static_assert(!is_a_path<"$[{}]", bool> && !is_a_path<"$[{}]", char> && !is_a_path<"$[{}]", double>);

template <class... Values>
concept two_paths_take =
    requires(const bytes &item, Values &...values) { cbor::structs::at_path<"$.a", "$.b">(item, values...); };
static_assert(two_paths_take<int, std::string> && !two_paths_take<int>);
template <class Function>
concept two_fields_go_into =
    requires(const bytes &item, Function &each) { cbor::structs::at_path<"$[*]", "$.a", "$.b">(item, each); };
static_assert(two_fields_go_into<void (*)(const std::string &, int)> && !two_fields_go_into<void (*)(int)>);
static_assert(!two_fields_go_into<void (*)(std::string &, int)> &&
              !two_fields_go_into<decltype([](const auto &, auto) {})>);

template <text path, class V>
concept schema_path_reads = requires(const bytes &item, V &value) {
    cbor::schema::at_path<cbor::path_expression{path.characters}, row>(item, value);
};
static_assert(schema_path_reads<"$.numbers[*]", takes_a_number> &&
              !schema_path_reads<"$.numbers[*]", std::uint32_t>);
static_assert(!schema_path_reads<"$.numbers[*]", void (*)(const std::string &)> &&
              !schema_path_reads<"$.motor[*]", takes_a_number>);

// Only a member of a fixed size at a fixed place is replaced, by a value of its own type.
template <text path, class V, class Bytes = bytes &>
concept replaces = requires(Bytes &&item, const V &value) {
    cbor::schema::replace_at_path<cbor::path_expression{path.characters}, row>(std::forward<Bytes>(item),
                                                                               value);
};
static_assert(replaces<"$.two[0].cc", std::uint32_t> && !replaces<"$.two[0].cc", int>);
static_assert(!replaces<"$.two[0].cc", std::uint32_t, const bytes &> &&
              !replaces<"$.names", std::vector<std::string>>);
static_assert(!replaces<"$.engines[0].cc", std::uint32_t> && !replaces<"$.chain[0].cc", std::uint32_t>);
static_assert(replaces<"$.three", std::array<std::uint16_t, 3>> && !replaces<"$.three[1]", std::uint16_t>);
static_assert(replaces<"$.key", std::array<std::byte, 8>> && !replaces<"$.key", std::array<std::byte, 9>>);
static_assert(replaces<"$.lap", std::chrono::milliseconds> && !replaces<"$.lap", std::chrono::nanoseconds>);

// A tag of the user is a number that no type of the standard library has and that the registry does not
// forbid.
template <auto tag>
concept takes_the_tag = requires { typename cbor::tagged_item<std::uint32_t, tag>; };
template <auto... tags> constexpr bool all_are_taken = (takes_the_tag<tags> && ...);
template <auto... tags> constexpr bool none_is_taken = (!takes_the_tag<tags> && ...);
static_assert(all_are_taken<63, 88, 1703, 3700, std::uint64_t{3700}, 65536, cbor::optional_tag{3700}>);
static_assert(
    none_is_taken<-3, true, cbor::untagged, 0, 1, 2, 3, 24, 28, 29, 64, 76, 87, 100, 258, 1001, 1002, 1004,
                  21334, 55799, 65535, 4294967295U, 18446744073709551615U, cbor::optional_tag{1}>);
static_assert(
    std::same_as<cbor::tagged_item<std::string, 3600>, cbor::tagged_item<std::string, std::int16_t{3600}>>);

template <std::uint8_t number>
concept is_a_simple_value =
    requires { typename std::integral_constant<std::uint8_t, cbor::simple_value{number}.number()>; };
static_assert(is_a_simple_value<0> && is_a_simple_value<19> && is_a_simple_value<32> &&
              is_a_simple_value<255>);
static_assert(!is_a_simple_value<20> && !is_a_simple_value<23> && !is_a_simple_value<24> &&
              !is_a_simple_value<31>);
static_assert(std::is_constructible_v<cbor::simple_value, std::uint8_t> &&
              !std::is_constructible_v<cbor::simple_value, int>);

} // namespace
