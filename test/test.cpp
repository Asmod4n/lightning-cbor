// The tests of the format. The first part is the test vectors of RFC 8949, which the compiler reads from the
// text of the RFC: the examples of Appendix A, and the items of Appendix F that are not well-formed. The
// second part is the classes of errors that a message can have. Both pass when this file compiles. A read
// outside of the bytes, an overflow or a leak is no constant expression, so it does not compile either. The
// third part is the diagnostic notation, and it passes when the program runs.
#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/edn_path.hpp>
#include <cbor/ip.hpp>
#include <cbor/parse_edn.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory_resource>
#include <new>
#include <optional>
#include <print>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace
{

using cbor::errc;
using bytes = std::vector<std::byte>;

constexpr unsigned char bytes_of_the_rfc[] = {
#embed "../refs/rfc8949.txt"
};
constexpr auto characters_of_the_rfc =
    std::bit_cast<std::array<char, sizeof(bytes_of_the_rfc)>>(bytes_of_the_rfc);
constexpr std::string_view rfc{characters_of_the_rfc};

constexpr std::string_view between(std::string_view first, std::string_view last)
{
    const std::string_view from_the_first = rfc.substr(rfc.find(first));
    return from_the_first.substr(0, from_the_first.find(last));
}

// The compiler keeps no std::string and no std::vector as a constant, so a vector of the RFC has fixed room.
constexpr std::size_t room_for_the_notation = 128;
constexpr std::size_t room_for_the_item = 64;
constexpr std::size_t room_for_the_vectors = 128;

struct test_vector {
    std::array<char, room_for_the_notation> notation{};
    std::size_t size_of_the_notation = 0;
    std::array<std::byte, room_for_the_item> encoded{};
    std::size_t size = 0;
    errc expected{};

    constexpr void append_to_the_notation(std::string_view text)
    {
        for (const char c : text)
            notation[size_of_the_notation++] = c;
    }
    constexpr std::string_view text() const { return {notation.data(), size_of_the_notation}; }
    constexpr std::span<const std::byte> item() const { return std::span{encoded}.first(size); }
};

struct test_vectors {
    std::array<test_vector, room_for_the_vectors> all{};
    std::size_t count = 0;
    constexpr std::span<const test_vector> rows() const { return std::span{all}.first(count); }
};

constexpr std::size_t digits_of_a_byte = 2;

constexpr bool is_a_byte_in_hex(std::string_view digits, unsigned &value)
{
    constexpr int base_of_hex = 16;
    const char *const end = std::to_address(digits.end());
    return digits.size() == digits_of_a_byte &&
           std::from_chars(std::to_address(digits.begin()), end, value, base_of_hex).ptr == end;
}

constexpr std::string_view trimmed(std::string_view cell)
{
    const auto first = cell.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view{}
                                           : cell.substr(first, cell.find_last_not_of(' ') - first + 1);
}

constexpr std::string_view take_until(std::string_view &text, char end)
{
    const std::string_view taken = text.substr(0, text.find(end));
    text.remove_prefix(std::min(text.size(), taken.size() + 1));
    return taken;
}

// A row of the table reads "|diagnostic | 0xhex |". A long example continues on the next row with an empty
// first cell; those rows are joined to the row before them.
constexpr test_vectors appendix_a = [] {
    constexpr std::string_view start_of_hex = "0x";
    test_vectors found;
    std::string_view text = between("\nAppendix A.  Examples", "\nAppendix B.");
    while (!text.empty()) {
        std::string_view line = take_until(text, '\n');
        const bool is_a_row = std::ranges::count(line, '|') == 3;
        if (!is_a_row)
            continue;
        take_until(line, '|');
        const std::string_view notation = trimmed(take_until(line, '|'));
        std::string_view hex = trimmed(take_until(line, '|'));
        if (hex.starts_with(start_of_hex)) {
            ++found.count;
            hex.remove_prefix(start_of_hex.size());
        } else if (found.count == 0 || notation == "Diagnostic") {
            continue;
        }
        test_vector &row = found.all[found.count - 1];
        // The table breaks a long example at a space, and trimmed took that space away.
        if (row.text().ends_with(',') && !notation.empty())
            row.append_to_the_notation(" ");
        row.append_to_the_notation(notation);
        for (unsigned value = 0; is_a_byte_in_hex(hex.substr(0, digits_of_a_byte), value);
             hex.remove_prefix(digits_of_a_byte))
            row.encoded[row.size++] = static_cast<std::byte>(value);
    }
    return found;
}();

// Appendix F.1 gives each list as a title that ends with a colon, then items in hex with commas between them.
// The lists before "Subkind 1" have too little data, and the lists from there on are syntax errors. An item
// is indefinite_length for the library where its list has that title, or where its first head has a length
// and does not state it: additional information 31 in the major types 2 to 5 (section 3.2.2 and 3.2.3).
constexpr bool states_no_length(unsigned initial_byte)
{
    constexpr unsigned values_of_the_additional_information = 32;
    const unsigned major_type = initial_byte / values_of_the_additional_information;
    return initial_byte % values_of_the_additional_information == 31 && major_type >= 2 && major_type <= 5;
}

constexpr test_vectors appendix_f = [] {
    constexpr std::string_view white_space = " \n";
    test_vectors found;
    std::string_view text = between("End of input in a head:", "\nAppendix G.");
    std::string title;
    errc of_the_list = errc::unexpected_end;
    bool is_inside_an_item = false;
    while (true) {
        text.remove_prefix(std::min(text.size(), text.find_first_not_of(white_space)));
        if (text.empty())
            return found;
        const std::string_view word = text.substr(0, text.find_first_of(white_space));
        text.remove_prefix(word.size());
        unsigned value = 0;
        if (title.empty() && word.size() <= digits_of_a_byte + 1 &&
            is_a_byte_in_hex(word.substr(0, digits_of_a_byte), value)) {
            if (!is_inside_an_item)
                found.all[found.count++].expected =
                    states_no_length(value) ? errc::indefinite_length : of_the_list;
            test_vector &row = found.all[found.count - 1];
            row.encoded[row.size++] = static_cast<std::byte>(value);
            is_inside_an_item = !word.ends_with(',');
            continue;
        }
        is_inside_an_item = false;
        title += word;
        if (title == "Indefinite-length")
            of_the_list = errc::indefinite_length;
        if (title.contains("Subkind"))
            of_the_list = errc::not_well_formed;
        if (word.ends_with(':'))
            title.clear();
    }
}();

template <class T> constexpr bool are_equal(const T &a, const T &b)
{
    if constexpr (std::same_as<T, double>)
        return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
    else
        return a == b;
}

// Every example with this notation gives the value, each cut of it is the end of the input and leaves T{},
// and the shortest example is what the library writes. The RFC gives an infinity in three widths.
template <class T> constexpr bool reads_the_example(std::string_view notation, const T &value)
{
    bool is_found = false;
    for (const test_vector &row : appendix_a.rows()) {
        if (row.text() != notation)
            continue;
        is_found = true;
        T read{};
        const auto whole = cbor::structs::decode(row.item(), read);
        if (!whole || whole.offset != row.size || !are_equal(read, value))
            return false;
        for (std::size_t count = 0; count < row.size; ++count) {
            const bytes cut(std::from_range, row.item().first(count));
            const auto r = cbor::structs::decode(cut, read);
            if (r.ec != errc::unexpected_end || r.offset != count || !are_equal(read, T{}))
                return false;
        }
    }
    return is_found;
}
template <class T> constexpr bool is_the_example(std::string_view notation, const T &value)
{
    bytes written;
    cbor::structs::encode(written, value);
    const test_vector *shortest = nullptr;
    for (const test_vector &row : appendix_a.rows())
        if (row.text() == notation && (shortest == nullptr || row.size < shortest->size))
            shortest = &row;
    return reads_the_example(notation, value) && std::ranges::equal(written, shortest->item());
}

// ---- RFC 8949, Appendix A ----

using pair = std::pair<std::uint8_t, std::uint8_t>;
struct a_number_and_a_list {
    std::uint8_t a;
    pair b;
    bool operator==(const a_number_and_a_list &) const = default;
};
struct one_text {
    std::string b;
    bool operator==(const one_text &) const = default;
};
struct five_texts {
    std::string e, d, c, b, a;
    bool operator==(const five_texts &) const = default;
};
struct nothing_that_must_be_there {
    std::optional<bool> a;
    bool operator==(const nothing_that_must_be_there &) const = default;
};
constexpr bytes one_to_four()
{
    return {std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
}

// Integers.
static_assert(is_the_example("0", std::uint64_t{0}));
static_assert(is_the_example("1", std::uint64_t{1}));
static_assert(is_the_example("10", std::uint64_t{10}));
static_assert(is_the_example("23", std::uint64_t{23}));
static_assert(is_the_example("24", std::uint64_t{24}));
static_assert(is_the_example("25", std::uint64_t{25}));
static_assert(is_the_example("100", std::uint64_t{100}));
static_assert(is_the_example("1000", std::uint64_t{1000}));
static_assert(is_the_example("1000000", std::uint64_t{1000000}));
static_assert(is_the_example("1000000000000", std::uint64_t{1000000000000}));
static_assert(is_the_example("18446744073709551615", std::uint64_t{18446744073709551615U}));
static_assert(is_the_example("-1", std::int64_t{-1}));
static_assert(is_the_example("-10", std::int64_t{-10}));
static_assert(is_the_example("-100", std::int64_t{-100}));
static_assert(is_the_example("-1000", std::int64_t{-1000}));
#if defined(__SIZEOF_INT128__)
__extension__ typedef __int128 signed_128;
constexpr signed_128 two_to_the_64 = static_cast<signed_128>(1) << 64;
static_assert(is_the_example("18446744073709551616", two_to_the_64));
static_assert(is_the_example("-18446744073709551616", -two_to_the_64));
static_assert(is_the_example("-18446744073709551617", -two_to_the_64 - 1));
#endif

// Floating-point numbers and simple values.
static_assert(is_the_example("0.0", 0.0));
static_assert(is_the_example("-0.0", -0.0));
static_assert(is_the_example("1.0", 1.0));
static_assert(is_the_example("1.1", 1.1));
static_assert(is_the_example("1.5", 1.5));
static_assert(is_the_example("65504.0", 65504.0));
static_assert(is_the_example("100000.0", 100000.0));
static_assert(is_the_example("3.4028234663852886e+38", 3.4028234663852886e+38));
static_assert(is_the_example("1.0e+300", 1.0e+300));
static_assert(is_the_example("5.960464477539063e-8", 5.960464477539063e-8));
static_assert(is_the_example("0.00006103515625", 0.00006103515625));
static_assert(is_the_example("-4.0", -4.0));
static_assert(is_the_example("-4.1", -4.1));
static_assert(is_the_example("Infinity", std::numeric_limits<double>::infinity()));
static_assert(is_the_example("-Infinity", -std::numeric_limits<double>::infinity()));
static_assert(is_the_example("NaN", std::numeric_limits<double>::quiet_NaN()));
static_assert(is_the_example("false", false));
static_assert(is_the_example("true", true));
static_assert(is_the_example("null", nullptr));
static_assert(is_the_example("undefined", cbor::undefined));
static_assert(is_the_example("simple(16)", cbor::simple_value{std::uint8_t{16}}));
static_assert(is_the_example("simple(255)", cbor::simple_value{std::uint8_t{255}}));

// Byte strings and text strings.
static_assert(is_the_example("h''", bytes{}));
static_assert(is_the_example("h'01020304'", one_to_four()));
static_assert(is_the_example(R"("")", std::string{}));
static_assert(is_the_example(R"("a")", std::string{"a"}));
static_assert(is_the_example(R"("IETF")", std::string{"IETF"}));
static_assert(is_the_example(R"("\"\\")", std::string{"\"\\"}));
static_assert(is_the_example(R"("\u00fc")", std::string{"\u00fc"}));
static_assert(is_the_example(R"("\u6c34")", std::string{"\u6c34"}));
static_assert(is_the_example(R"("\ud800\udd51")", std::string{"\U00010151"}));

// Arrays. The library writes a list of numbers as a typed array (RFC 8746), so the long list is only read.
static_assert(is_the_example("[]", std::vector<std::string>{}));
static_assert(is_the_example("[1, 2, 3]", std::tuple<std::uint8_t, std::uint8_t, std::uint8_t>{1, 2, 3}));
static_assert(is_the_example("[1, [2, 3], [4, 5]]", std::tuple<std::uint8_t, pair, pair>{1, {2, 3}, {4, 5}}));
static_assert(is_the_example(R"(["a", {"b": "c"}])", std::tuple<std::string, one_text>{"a", {"c"}}));
static_assert(reads_the_example(
    "[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25]",
    std::vector<std::uint8_t>{1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13,
                              14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25}));

// Maps. No map of the standard library is constexpr in C++23, so a struct reads each example that has names.
static_assert(is_the_example("{}", nothing_that_must_be_there{}));
static_assert(is_the_example(R"({"a": 1, "b": [2, 3]})", a_number_and_a_list{1, {2, 3}}));
static_assert(is_the_example(R"({"a": "A", "b": "B", "c": "C", "d": "D", "e": "E"})",
                             five_texts{"E", "D", "C", "B", "A"}));

// Tags.
static_assert(is_the_example("1(1363896240)", std::chrono::sys_seconds{std::chrono::seconds{1363896240}}));
static_assert(is_the_example("23(h'01020304')", cbor::tagged_item<bytes, 23>{one_to_four()}));
static_assert(is_the_example(R"(32("http://www.example.com"))",
                             cbor::tagged_item<std::string, 32>{"http://www.example.com"}));

// Each example is one whole item for doc_end, or it states no length, and the library reads no such item.
static_assert(appendix_a.count == 81);
static_assert(std::ranges::all_of(appendix_a.rows(), [](const test_vector &row) {
    const auto r = cbor::doc_end(row.item());
    return row.text().contains('_') ? r.ec == errc::indefinite_length : r && r.offset == row.size;
}));

// ---- RFC 8949, Appendix F ----

static_assert(std::ranges::all_of(appendix_f.rows(), [](const test_vector &row) {
    return cbor::doc_end(row.item()).ec == row.expected;
}));

// ---- The classes of errors that a CBOR message can have ----

template <class T> constexpr bytes encoded(const T &value)
{
    bytes item;
    cbor::structs::encode(item, value);
    return item;
}

// A head of the major type with this argument (RFC 8949, section 3).
constexpr unsigned major_type_byte_string = 2;
constexpr unsigned major_type_text_string = 3;
constexpr unsigned major_type_array = 4;
constexpr unsigned major_type_map = 5;
constexpr unsigned major_type_tag = 6;
constexpr bytes head(unsigned major_type, std::uint64_t argument)
{
    constexpr unsigned bits_of_the_additional_information = 5;
    bytes item = encoded(argument);
    item.front() |= static_cast<std::byte>(major_type << bits_of_the_additional_information);
    return item;
}
constexpr bytes joined(bytes first, const bytes &second)
{
    first.append_range(second);
    return first;
}

// The read gives this error, and it empties a value that was there before.
template <class T> constexpr bool is_refused(const bytes &item, errc code, const T &before)
{
    T read = before;
    return cbor::structs::decode(item, read).ec == code && are_equal(read, T{});
}

// The item has another type than the program asks for.
static_assert(is_refused<std::uint64_t>(encoded(std::string{"7"}), errc::incorrect_type, 7));
static_assert(is_refused<std::string>(encoded(7), errc::incorrect_type, "before"));
static_assert(is_refused<std::string>(encoded(one_to_four()), errc::incorrect_type, "before"));
static_assert(is_refused<bytes>(encoded(std::string{"text"}), errc::incorrect_type, one_to_four()));
static_assert(is_refused<bool>(encoded(1), errc::incorrect_type, true));
static_assert(is_refused<double>(encoded(true), errc::incorrect_type, 7.0));
static_assert(is_refused<std::vector<std::string>>(encoded(one_text{"b"}), errc::incorrect_type, {"before"}));
static_assert(is_refused<one_text>(encoded(std::pair<std::string, std::string>{"b", "c"}),
                                   errc::incorrect_type, {"before"}));
static_assert(is_refused<one_text>(encoded(nullptr), errc::incorrect_type, {"before"}));
static_assert(is_refused<pair>(encoded(std::tuple<int, int, int>{1, 2, 3}), errc::incorrect_type, {7, 7}));
static_assert(is_refused<std::variant<std::uint8_t, std::string>>(encoded(true), errc::incorrect_type,
                                                                  "before"));
static_assert(is_refused<cbor::tagged_item<std::uint8_t, 40000>>(
    encoded(cbor::tagged_item<std::uint8_t, 40001>{1}), errc::incorrect_type, {7}));

// The number does not fit into the type.
static_assert(is_refused<std::uint8_t>(encoded(256), errc::result_out_of_range, 7));
static_assert(is_refused<std::int8_t>(encoded(-129), errc::result_out_of_range, 7));
constexpr std::uint64_t greatest_number = std::numeric_limits<std::uint64_t>::max();
static_assert(is_refused<std::int64_t>(encoded(greatest_number), errc::result_out_of_range, 7));

// The message states 30 bytes, and one is there. Then it states the greatest count of bytes, of elements and
// of pairs, and one item is there. The compiler has no memory for such a count, so the library asks for none.
static_assert(is_refused<std::string>(joined(head(major_type_text_string, 30), encoded(1)),
                                      errc::unexpected_end, "before"));
static_assert(is_refused<std::string>(joined(head(major_type_text_string, greatest_number), encoded(1)),
                                      errc::unexpected_end, "before"));
static_assert(is_refused<bytes>(joined(head(major_type_byte_string, greatest_number), encoded(1)),
                                errc::unexpected_end, one_to_four()));
static_assert(is_refused<std::vector<std::string>>(joined(head(major_type_array, greatest_number),
                                                          encoded(std::string{})),
                                                   errc::unexpected_end, {"before"}));
static_assert(is_refused<nothing_that_must_be_there>(joined(head(major_type_map, greatest_number),
                                                            encoded(std::string{})),
                                                     errc::unexpected_end, {true}));

// A key is there twice, or a member of the struct has no key in the map.
constexpr bytes pair_of_b()
{
    return joined(encoded(std::string{"b"}), encoded(std::string{"value"}));
}
static_assert(is_refused<one_text>(joined(head(major_type_map, 2), joined(pair_of_b(), pair_of_b())),
                                   errc::duplicate_key, {"before"}));
static_assert(is_refused<one_text>(head(major_type_map, 0), errc::key_not_found, {"before"}));

// The text is not UTF-8.
static_assert(is_refused<std::u8string>(encoded(std::string{"\xff"}), errc::invalid_utf8, u8"before"));

// The items stand one inside of the other, deeper than the compiler lets a function call itself. So the
// library does not call itself for the depth of a message, and no message uses up the stack.
template <unsigned MajorType> constexpr bool passes_a_deep_item()
{
    constexpr std::size_t depth = 2000;
    bytes nested(depth, head(MajorType, 1).front());
    const bool is_cut = cbor::doc_end(nested).ec == errc::unexpected_end;
    nested.append_range(encoded(1));
    const auto whole = cbor::doc_end(nested);
    return is_cut && whole && whole.offset == nested.size();
}
static_assert(passes_a_deep_item<major_type_array>());
static_assert(passes_a_deep_item<major_type_tag>());

// No type reads an item that is not well-formed.
template <class T> constexpr bool is_never_read(const T &before)
{
    return std::ranges::all_of(appendix_f.rows(), [&](const test_vector &row) {
        T read = before;
        const auto r = cbor::structs::decode(row.item(), read);
        return !r && are_equal(read, T{});
    });
}
static_assert(is_never_read<std::uint64_t>(7));
static_assert(is_never_read<double>(7.0));
static_assert(is_never_read<std::string>("before"));
static_assert(is_never_read<bytes>(one_to_four()));
static_assert(is_never_read<std::vector<std::string>>({"before"}));
static_assert(is_never_read<nothing_that_must_be_there>({true}));

// ---- A data item of any kind: RFC 8949, section 1.2 ----

// A program that does not know what a peer sends keeps the item and writes the same bytes to the next peer.
using any_item = cbor::data_item<std::byte>;
static_assert(std::ranges::all_of(appendix_a.rows(), [](const test_vector &row) {
    any_item item;
    const auto r = cbor::structs::decode(row.item(), item);
    if (row.text().contains('_'))
        return r.ec == errc::indefinite_length && item.empty();
    return r && r.offset == row.size && std::ranges::equal(item, row.item()) &&
           std::ranges::equal(encoded(item), row.item());
}));

// It never holds bytes that are no whole item, also where it held an item before.
constexpr any_item first_example = [] {
    any_item item;
    const auto r = cbor::structs::decode(appendix_a.rows().front().item(), item);
    return r ? item : any_item{};
}();
static_assert(!first_example.empty() && is_never_read<any_item>(first_example));

// The program finds out the kind of each element, and an item takes nothing of the item behind it.
static_assert([] {
    const bytes message = encoded(std::tuple{std::uint8_t{7}, std::string{"a"}, nullptr, one_to_four()});
    std::vector<any_item> items;
    const auto r = cbor::structs::decode(message, items);
    std::uint8_t number = 0;
    std::string text;
    bytes last;
    return r && items.size() == 4 && cbor::structs::decode(items.front(), number).ec == errc{} &&
           number == 7 && cbor::structs::decode(items[1], number).ec == errc::incorrect_type &&
           cbor::structs::decode(items[1], text).ec == errc{} && text == "a" &&
           cbor::structs::decode(items.back(), last).ec == errc{} && last == one_to_four() &&
           encoded(items) == message;
}());

// A record with one open member, and a tag of the program around an item that only the tag describes.
struct list_of_a_peer {
    std::string name;
    std::vector<std::string> what;
};
struct entry {
    std::string name;
    any_item what;
    std::optional<any_item> note;
};
static_assert([] {
    using secret = cbor::tagged_item<any_item, 40000>;
    const bytes message = encoded(list_of_a_peer{"ann", {"x", "y"}});
    entry read;
    const auto r = cbor::structs::decode(message, read);
    std::vector<std::string> what;
    const bool is_kept = r && !read.note.has_value() && cbor::structs::decode(read.what, what).ec == errc{} &&
                         what.size() == 2;
    const bytes tagged = encoded(secret{read.what});
    secret opened;
    any_item found;
    return is_kept && cbor::structs::decode(tagged, opened).ec == errc{} && opened.content == read.what &&
           cbor::structs::at_path<"$.what[1]">(message, found).ec == errc{} &&
           std::ranges::equal(found, encoded(std::string{"y"})) &&
           cbor::structs::at_path(message, found, "$.absent").ec == errc::path_not_found && found.empty();
}());

// Two items are equal as two keys of a map are (RFC 8949, section 5.6.1). The table holds NaN and Infinity in
// three widths each, and 0.0 is equal to -0.0. The order puts each item after all that are less, or a
// std::map would lose a key.
struct item_with_its_text {
    any_item item;
    std::string_view text;
};
static_assert([] {
    std::vector<item_with_its_text> all;
    for (const test_vector &row : appendix_a.rows()) {
        if (row.text().contains('_'))
            continue;
        any_item item;
        if (cbor::structs::decode(row.item(), item).ec != errc{})
            return false;
        all.push_back({item, row.text() == "-0.0" ? "0.0" : row.text()});
    }
    std::ranges::sort(all, {}, &item_with_its_text::item);
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = i; j < all.size(); ++j)
            if ((all[i].item == all[j].item) != (all[i].text == all[j].text) || all[j].item < all[i].item)
                return false;
    return true;
}());

// Only valid CBOR goes to a peer. So an item that is empty, or whose buffer the program changed after the
// read, is no message, and a write of it is no constant expression.
enum class state { is_read, is_empty, is_changed };
template <state State> constexpr std::size_t size_after_a_write()
{
    bytes message = encoded(std::string{"a"});
    any_item item;
    const auto r = cbor::structs::decode(std::span<const std::byte>{message}, item);
    if (!r || State == state::is_empty)
        item = {};
    if (State == state::is_changed)
        message.front() = head(major_type_text_string, 2).front();
    return encoded(item).size();
}
template <state State>
concept is_written = requires { typename std::integral_constant<std::size_t, size_after_a_write<State>()>; };
static_assert(is_written<state::is_read>);
static_assert(!is_written<state::is_empty> && !is_written<state::is_changed>);

// ---- The diagnostic notation: draft-ietf-cbor-edn-literals-29, and JSON ----
//
// The standard library reads and writes no floating-point number at compile time, so these checks run.

int count_of_failures = 0;
void check(bool holds, std::string_view text)
{
    if (holds)
        return;
    ++count_of_failures;
    std::println("failed: {}", text);
}

// A program that reads from a pipe keeps its message as characters, so each text is read into both.
struct result_and_message {
    std::size_t offset;
    errc ec;
    bytes message;
    bool operator==(const result_and_message &) const = default;
};
template <class B> result_and_message read_behind_an_item(std::string_view text)
{
    std::vector<B> message;
    cbor::structs::encode(message, true);
    const auto r = cbor::parse_edn(message, text);
    return {r.offset, r.ec, bytes(std::from_range, std::as_bytes(std::span{message}))};
}

template <class T> void all_are(const T &value, std::initializer_list<std::string_view> texts)
{
    for (const std::string_view text : texts) {
        const result_and_message expected{text.size(), errc{}, joined(encoded(true), encoded(value))};
        check(read_behind_an_item<std::byte>(text) == expected, text);
        check(read_behind_an_item<char>(text) == expected, text);
    }
}

void is_an_error(std::string_view text, errc code, std::size_t place)
{
    const result_and_message expected{place, code, encoded(true)};
    check(read_behind_an_item<std::byte>(text) == expected, text);
    check(read_behind_an_item<char>(text) == expected, text);
}

// Each example of RFC 8949 gives the item of the table, and what diagnose writes for the item gives it again.
void the_examples_of_the_rfc_are_read_and_written()
{
    for (const test_vector &row : appendix_a.rows()) {
        if (row.text().contains('_'))
            continue;
        const bool is_a_longer_form = std::ranges::any_of(appendix_a.rows(), [&](const test_vector &other) {
            return other.text() == row.text() && other.size < row.size;
        });
        bytes message;
        check(bool{cbor::parse_edn(message, row.text()).ec == errc{}}, row.text());
        check(is_a_longer_form || std::ranges::equal(message, row.item()), row.text());
        std::string text;
        const auto written = cbor::diagnose(text, row.item());
        bytes again;
        const auto read = cbor::parse_edn(again, text);
        check(written && read && again == message, text);
    }
}

// The texts of one call stand in the draft as the same value: sections 2.1 to 2.4 and 3.1 to 3.5.
void the_examples_of_the_draft_are_read()
{
    all_are(4711, {"4711", "0x1267", "0o11147", "0b1001001100111", "0x1267_3", "4711 /* HMAC 256/64 */"});
    all_are(1.5, {"1.5", "0.15e1", "15e-1", "0x1.8p0", "0x18p-4", "1.5_2", "float'3e00'"});
    all_are(0, {"0", "-0", "/HMAC 256//64/ 0 # a comment\n"});
    all_are(std::string{"Domino's \U0001F073 + \u2318"},
            {R"("D\u{6f}mino's \u{1F073} + \u{2318}")", R"("D\u006Fmino's \uD83C\uDC73 + \u2318")",
             "\"Domino's \U0001F073 + \u2318\""});
    all_are(std::string{R"([^ \t\n\r"'`])"}, {R"(``[^ \t\n\r"'`]``)", R"("[^ \\t\\n\\r\"'`]")"});
    all_are(std::string{"``text''"}, {"```\n``text''```", "```\r\n``text''```"});
    all_are(std::string{"a = ``foo``"}, {"``` a = ``foo`` ```"});
    all_are(std::tuple{1, 2, 3}, {"[1, 2, 3]", "[1, 2, 3,]", "[1  2  3]", "[1  2  3,]", "[1  2, 3]",
                                  "[1  2, 3,]", "[1, 2  3]", "[1, 2  3,]", "[_1 1, 2, 3]"});
    all_are(one_text{"c"}, {R"({"b": "c"})", R"({"b": "c",})", "{_1 `b`:`c` }"});
    const std::string hello = "Hello world";
    all_are(bytes(std::from_range, std::as_bytes(std::span{hello})),
            {"'Hello world'", "h'48656c6c6f20776f726c64'", "h'4 86 56c 6c6f /a comment/\n 20776 f726c64'",
             "b64'SGVsbG8gd29ybGQ'", "b64'SGVsbG8gd29ybGQ= # a comment'", "b64<<`SGVsbG8gd29ybGQ`>>",
             "b1<<'Hello', h'20', \"world\">>"});
    all_are(hello, {"t1<<\"Hello\", h'20', 'world'>>", "t1'Hello world'"});
    all_are(joined(encoded(hello), encoded(nullptr)), {R"(<<"Hello world", null>>)"});
}

// A person reads the bytes of a text as the text, and all other bytes in base 16. The content of a tag is a
// number or another format, so it is no text by chance.
void is_written_as(std::string_view text, std::string_view as_it_was_read)
{
    bytes message;
    std::string written;
    const auto read = cbor::parse_edn(message, as_it_was_read);
    const auto shown = cbor::diagnose(written, message);
    check(read && shown && written == text, text);
}
void a_byte_string_that_is_a_text_is_written_as_one()
{
    is_written_as("'Hello world'", "h'48656c6c6f20776f726c64'");
    is_written_as("''", "h''");
    is_written_as("'gr\u00fc\u00df \U0001F073'", "h'6772c3bcc39f20f09f81b3'");
    is_written_as(R"('a\'b"c\\d\te\nf\r')", "h'61276222635c6409650a660d'");
    is_written_as(R"("a'b\"c")", R"("a'b\"c")");
    // Bytes stay bytes and a text stays a text, in both directions.
    is_written_as(R"(["a", 'a', {'k': 'v'}])", R"([t1<<h'61'>>, h'61', {h'6b': h'76'}])");
    for (const std::string_view text : {"h'ff'", "h'61ff'", "h'c3'", "h'c080'", "h'eda080'", "h'6100'",
                                        "h'1b'", "h'7f'", "64(h'4142')", "24(h'6449455446')", "2(h'41')"})
        is_written_as(text, text);
}

// A log holds times. Table 3 of the draft gives the numbers; the two texts of a leap second and of an offset
// are examples of RFC 3339, section 5.8.
void a_time_is_read_and_written()
{
    all_are(-14159024, {"dt'1969-07-21T02:56:16Z'"});
    all_are(-14159024.0, {"dt'1969-07-21T02:56:16.0Z'", "dt'1969-07-21T02:56:16.000Z'"});
    all_are(-14159023.5, {"dt'1969-07-21T02:56:16.5Z'", "dt`1969-07-21T02:56:16.5Z`",
                          "dt<<'1969-07-21T02:56:16.5Z'>>", "dt<<\"1969-07-21T02:56:16.5Z\">>",
                          "dt<<`1969-07-21T02:56:16.5Z`>>", "dt'1969-07-21t02:56:16.50z'"});
    all_are(std::chrono::sys_seconds{std::chrono::seconds{-14159024}}, {"DT'1969-07-21T02:56:16Z'"});
    all_are(662688000, {"dt'1990-12-31T23:59:60Z'", "dt'1990-12-31T15:59:60-08:00'"});
    all_are(851042397, {"dt'1996-12-19T16:39:57-08:00'", "dt'1996-12-20T00:39:57Z'"});
    all_are(-0.5, {"dt'1969-12-31T23:59:59.5Z'"});
    // What a person reads in the log gives the same item again.
    for (const std::string_view text :
         {"DT'1969-07-21T02:56:16Z'", "DT'1969-07-21T02:56:16.0Z'", "DT'1969-07-21T02:56:16.5Z'",
          "DT'1970-01-01T00:00:00Z'", "DT'1970-01-01T00:00:00.0Z'", "DT'1969-12-31T23:59:59.999999Z'",
          "DT'0000-01-01T00:00:00Z'", "DT'9999-12-31T23:59:59Z'", "DT'2026-12-30T16:00:00.123Z'",
          // No date has these values.
          "1(253402300800)", "1(-62167219201)", "1(18446744073709551615)", "1(-18446744073709551616)",
          "1(-0.0)", "1(1.0e-300)", "1(NaN)", "1(Infinity)", "1(\"text\")",
          // RFC 9581: the base time of an extended time and of a period. An uncertainty is no time, and a
          // time in TAI is not one in UTC.
          "1001({1: dt'2023-10-19T14:12:34Z', -6: 873294, -7: {1: 0, -6: 1000}})",
          "1001({-1: 0, 1: dt'2023-10-19T14:12:34Z'})", "1001({1: 1697724754, -1: 1})",
          "1001({1: 1697724754, -13: \"x\"})", "1001({1: 1697724754, 13: 1})", "1001({[1]: 5})",
          "1003([{1: dt'2023-10-19T14:12:34Z'}, null, {1: 90}])", "1002({1: 90, -3: 250})"})
        is_written_as(text, text);
}

// A log holds addresses and networks. The first texts are table 4 of the draft and RFC 9164, section 4.2.
void an_address_is_read_and_written()
{
    is_written_as("IP'192.0.2.42'", "52(h'c000022a')");
    is_written_as("IP'192.0.2.0/24'", "52([24, h'c00002'])");
    is_written_as("IP'2001:db8::42'", "54(h'20010db8000000000000000000000042')");
    is_written_as("IP'2001:db8::/64'", "54([64, h'20010db8'])");
    is_written_as("IP'2001:db8:1230::/44'", "54([44, h'20010db81230'])");
    is_written_as("IP'::/128'", "54([128, h''])");
    is_written_as("[h'c000022a', h'c000022a', [24, h'c00002']]",
                  "[ip'192.0.2.42', ip<<'192.0.2.42'>>, ip'192.0.2.0/24']");
    // One form of the text for each address: RFC 5952, sections 4 and 5.
    is_written_as("IP'2001:db8::1'", "IP'2001:0DB8::0001'");
    is_written_as("IP'2001:db8::2:1'", "IP'2001:db8:0:0:0:0:2:1'");
    is_written_as("IP'2001:db8:0:1:1:1:1:1'", "IP'2001:db8::1:1:1:1:1'");
    is_written_as("IP'2001:0:0:1::1'", "IP'2001:0:0:1:0:0:0:1'");
    is_written_as("IP'2001:db8::1:0:0:1'", "IP'2001:db8:0:0:1:0:0:1'");
    is_written_as("IP'::ffff:192.0.2.1'", "IP'0:0:0:0:0:ffff:c000:201'");
    for (const std::string_view text :
         {"IP'::'", "IP'::1'", "IP'1::'", "IP'1:2:3:4:5:6:7:8'", "IP'0.0.0.0/0'", "IP'255.255.255.0'",
          // An address of an interface keeps its bits, and it can have a zone.
          "52([ip'192.0.2.42', 24])", "54([ip'fe80::202:2ff:ffff:fe03:303', 64, 42])",
          // What RFC 9164 does not allow stays as the bytes that it is.
          "52([20, h'616263'])", "52([24, h'c0000200'])", "54([44, h'20010db81233'])", "52(h'61626364ff')",
          "54(h'c000022a')", "52([33, h'c0'])", "54([ip'2001:db8::1', null])", "52(\"192.0.2.1\")"})
        is_written_as(text, text);
}

// A peer chooses between the tags 0, 1 and 1001 for a time and between 100 and 1004 for a date, so a program
// reads each of them into the same type. The message comes from the notation, because encode writes one form.
template <class T> void is_read_as(std::string_view notation, const T &expected)
{
    bytes message;
    T value{};
    const auto parsed = cbor::parse_edn(message, notation);
    const auto read = cbor::structs::decode(message, value);
    check(parsed && read && read.offset == message.size() && value == expected, notation);
}
template <class T> void is_not_read(std::string_view notation, errc code, std::size_t place)
{
    bytes message;
    T value{};
    const auto parsed = cbor::parse_edn(message, notation);
    const auto read = cbor::structs::decode(message, value);
    check(parsed && read.ec == code && read.offset == place && value == T{}, notation);
}
void each_tag_of_a_time_is_read()
{
    using namespace std::chrono_literals;
    using namespace std::chrono;
    const sys_seconds at_five = sys_days{2026y / December / 17} + 5h;
    is_read_as("0(\"2026-12-17T05:00:00Z\")", at_five);
    is_read_as("0(\"2026-12-17T06:00:00.000+01:00\")", at_five);
    is_read_as<sys_time<nanoseconds>>("0(\"2026-12-17T05:00:00.123456789Z\")", at_five + 123456789ns);
    is_read_as<sys_time<milliseconds>>("0(\"2026-12-17T05:00:00.5Z\")", at_five + 500ms);
    is_read_as<sys_time<nanoseconds>>("DT'2026-12-17T05:00:00Z'", at_five);
    is_read_as<sys_time<nanoseconds>>("DT'2026-12-17T05:00:00.5Z'", at_five + 500ms);
    // A number of double precision gives back the milliseconds and the microseconds that a peer put into it.
    is_read_as<sys_time<milliseconds>>("DT'2026-12-17T05:00:00.123Z'", at_five + 123ms);
    is_read_as<sys_time<milliseconds>>("DT'2026-12-17T05:00:00.999Z'", at_five + 999ms);
    is_read_as<sys_time<microseconds>>("DT'2026-12-17T05:00:00.123456Z'", at_five + 123456us);
    is_read_as<sys_time<milliseconds>>("DT'1969-12-31T23:59:59.9Z'", sys_seconds{} - 100ms);
    is_read_as<sys_time<milliseconds>>("1(float'3dcccccd')", sys_seconds{} + 100ms);
    // A peer that multiplies its milliseconds by 0.001 gives the number beside the nearest one. A number that
    // is further away names another time.
    is_read_as<sys_time<milliseconds>>("1(float'41dac8db14008313')", at_five + 8ms);
    is_not_read<sys_time<milliseconds>>("1(float'41dac8db14008315')", errc::result_out_of_range, 1);
    // The number of half precision that is nearest to 10 microseconds is a subnormal one.
    is_read_as<sys_time<microseconds>>("1(float'00a8')", sys_seconds{} + 10us);
    // Many times with the shortest tag take few bytes, and the count of a list or a map must allow that.
    using times = std::vector<sys_time<milliseconds>>;
    is_read_as("[1(5), 1(6), 1(7)]", times{sys_seconds{5s}, sys_seconds{6s}, sys_seconds{7s}});
    is_read_as("{1: 1(5)}", std::map<int, sys_time<nanoseconds>>{{1, sys_seconds{5s}}});
    is_read_as<sys_time<nanoseconds>>("1001({1: 5, -9: 3})", sys_seconds{5s} + 3ns);
    is_read_as<year_month_day>("1004(\"2026-12-17\")", 2026y / December / 17);
    is_read_as<year_month_day>("100(20804)", 2026y / December / 17);
    is_not_read<sys_time<milliseconds>>("DT'2026-12-17T05:00:00.1234Z'", errc::result_out_of_range, 1);
    is_not_read<sys_seconds>("DT'2026-12-17T05:00:00.5Z'", errc::result_out_of_range, 1);
    is_not_read<sys_seconds>("0(\"2026-12-17T05:00:00.5Z\")", errc::result_out_of_range, 1);
    is_not_read<sys_time<milliseconds>>("0(\"2026-12-17T05:00:00.0001Z\")", errc::result_out_of_range, 1);
    for (const std::string_view text :
         {"1(1.0e300)", "1(-1.0e300)", "1(NaN)", "1(Infinity)", "1(18446744073709551615)",
          "1(9223372036854775807)", "DT'9999-12-31T23:59:59Z'", "0(\"9999-12-31T23:59:59Z\")"})
        is_not_read<sys_time<nanoseconds>>(text, errc::result_out_of_range, 1);
    // RFC 4287, section 3.3, asks for the uppercase letters, and nothing else stands in the text.
    for (const std::string_view text :
         {"0(\"2026-12-17t05:00:00Z\")", "0(\"2026-12-17T05:00:00z\")", "0(\"2026-12-17T05:00:00\")",
          "0(\"2026-12-17 05:00:00Z\")", "0(\"2026-12-17T05:00:00Z \")", "0(\"\")"}) {
        is_not_read<sys_seconds>(text, errc::invalid_argument, 1);
        is_not_read<sys_time<nanoseconds>>(text, errc::invalid_argument, 1);
    }
    is_not_read<year_month_day>("1004(\"2026-02-29\")", errc::invalid_argument, 3);
    is_not_read<year_month_day>("1004(\"2026-12-17T05:00:00Z\")", errc::invalid_argument, 3);
    is_not_read<year_month_day>("1004(20804)", errc::incorrect_type, 3);
    is_not_read<sys_seconds>("0(5)", errc::incorrect_type, 1);
    is_not_read<sys_time<nanoseconds>>("1(\"5\")", errc::incorrect_type, 1);
    is_not_read<sys_time<nanoseconds>>("1002({1: 5})", errc::incorrect_type, 0);
}

// The three forms of RFC 9581, section 5, and exactly two of the three elements.
void a_period_is_read()
{
    using namespace std::chrono_literals;
    const std::chrono::sys_time<std::chrono::nanoseconds> start{5s};
    is_read_as("1003([{1: 5}, {1: 9, -3: 500}])", cbor::period{start, start + 4500ms});
    is_read_as("1003([{1: 5}, null, {1: 4}])", cbor::period{start, start + 4s});
    is_read_as("1003([null, {1: 9}, {1: 4}])", cbor::period{start, start + 4s});
    for (const std::string_view text :
         {"1003([{1: 5}])", "1003([{1: 5}, {1: 9}, {1: 4}])", "1003([null, null, {1: 4}])", "1003({1: 5})"})
        is_not_read<cbor::period>(text, errc::incorrect_type, 3);
    is_not_read<cbor::period>("1003([{1: 5}, null])", errc::incorrect_type, 7);
    is_not_read<cbor::period>("1003([{1: 5}, null, null])", errc::incorrect_type, 8);
    is_not_read<cbor::period>("1003([{1: 9000000000}, null, {1: 9000000000}])", errc::result_out_of_range, 3);
    is_not_read<cbor::period>("1001({1: 5})", errc::incorrect_type, 0);
}

template <class T> T value_of(std::string_view text)
{
    T value{};
    const auto r = cbor::from_chars(text, value);
    check(r && r.offset == text.size(), text);
    return value;
}
// A filter takes an address out of a line of text and sees where it ends. A text that only looks like an
// address, or that somebody made to break the reader, is an error.
void an_address_in_a_line_of_text_is_read()
{
    using cbor::ip_address;
    using cbor::ip_network;
    const auto reads = [](std::string_view text, std::string_view characters, auto expected) {
        auto value = decltype(expected){};
        const auto r = cbor::from_chars(text, value);
        check(r && r.offset == characters.size() && value == expected, text);
    };
    const auto is_refused = [](std::string_view text, auto value) {
        const auto r = cbor::from_chars(text, value);
        check(!r && r.offset == 0 && r.ec == errc::invalid_argument && value == decltype(value){}, text);
    };
    const ip_address of_ipv4{std::array{std::byte{192}, std::byte{0}, std::byte{2}, std::byte{7}}};
    std::array<std::byte, 16> octets{std::byte{0xfe}, std::byte{0x80}};
    octets.back() = std::byte{1};
    const ip_address of_ipv6{octets};
    for (const std::string_view text : {"192.0.2.7", "192.0.2.7:80", "192.0.2.7.", "192.0.2.7/24"})
        reads(text, "192.0.2.7", of_ipv4);
    for (const std::string_view text : {"fe80::1%eth0", "fe80::1: up", "fe80::1]:443", "fe80::1."})
        reads(text, "fe80::1", of_ipv6);
    for (const std::string_view text : {"FE80:0::1", "fe80:0:0:0:0:0:0:1", "fe80::0.0.0.1"})
        reads(text, text, of_ipv6);
    reads("::", "::", ip_address{std::array<std::byte, 16>{}});
    const std::string of_a_hostile_length(100'000, '1');
    const std::string of_hostile_groups = [] {
        std::string groups;
        for (int i = 0; i < 20'000; ++i)
            groups += "1:";
        return groups + "1";
    }();
    constexpr std::string_view with_a_null{"192.0.2.7\0a", 11};
    reads(with_a_null, "192.0.2.7", of_ipv4);
    for (const std::string_view text : std::initializer_list<std::string_view>{"",
                                                                               "192.0.2",
                                                                               "192.0.2.256",
                                                                               "192.0.2.07",
                                                                               "1.2.3.4.5",
                                                                               "192.0.2.7a",
                                                                               "192.0.2.7_",
                                                                               " 192.0.2.7",
                                                                               "[2001:db8::1]:443",
                                                                               "1:2:3",
                                                                               "05:00:00",
                                                                               "1:2:3:4:5:6:7:8:9",
                                                                               "1::2::3",
                                                                               "::12345",
                                                                               "::error",
                                                                               "::1.2.3.4.5",
                                                                               "1:2:3:4:5:6:7::8:9",
                                                                               ".",
                                                                               "1..2.3.4",
                                                                               ":",
                                                                               ":1",
                                                                               of_a_hostile_length,
                                                                               of_hostile_groups}) {
        is_refused(text, ip_address{});
        is_refused(text, ip_network{});
    }
    // An address alone is the network of this one address.
    reads("192.0.2.7/index", "192.0.2.7", ip_network{of_ipv4});
    for (const std::string_view text : {"192.0.2.7/24", "192.0.2.0/33", "192.0.2.0/024", "192.0.2.0/24a",
                                        "192.0.2.0/24.5", "::/129", "::/1000", "2001:db8::/28"})
        is_refused(text, ip_network{});
}
void an_address_of_a_peer_is_read()
{
    using cbor::ip_address;
    using cbor::ip_network;
    is_read_as("IP'192.0.2.42'", value_of<ip_address>("192.0.2.42"));
    is_read_as("IP'2001:db8::42'", value_of<ip_address>("2001:db8::42"));
    is_read_as("IP'192.0.2.0/24'", value_of<ip_network>("192.0.2.0/24"));
    is_read_as("IP'2001:db8:1230::/44'", value_of<ip_network>("2001:db8:1230::/44"));
    is_read_as("IP'::/128'", value_of<ip_network>("::/128"));
    // RFC 9164, section 3.1.2: where a network is expected, all bits of an address count.
    is_read_as("IP'192.0.2.42'", value_of<ip_network>("192.0.2.42/32"));
    // RFC 9164, section 4.3: the decoder checks the bits behind the prefix and the zeros at the end.
    is_not_read<ip_network>("52([20, h'616263'])", errc::result_out_of_range, 4);
    is_not_read<ip_network>("52([24, h'c0000200'])", errc::result_out_of_range, 5);
    is_not_read<ip_network>("52([33, h'c0'])", errc::result_out_of_range, 3);
    is_not_read<ip_network>("52([32, h'c000020101'])", errc::result_out_of_range, 5);
    is_not_read<ip_network>("52([h'c0000201', 24])", errc::incorrect_type, 3);
    is_not_read<ip_address>("52([24, h'c00002'])", errc::incorrect_type, 2);
    is_not_read<ip_address>("52(h'c00002')", errc::result_out_of_range, 2);
    is_not_read<ip_address>("54(h'c0000201')", errc::result_out_of_range, 2);
    is_not_read<ip_address>("52(\"192.0.2.1\")", errc::incorrect_type, 2);
    is_not_read<ip_address>("h'c0000201'", errc::incorrect_type, 0);
    // An address is a key of a map, and its tag selects it in a std::variant.
    using any_of_them = std::variant<ip_address, cbor::period, std::string>;
    is_read_as(
        "{IP'192.0.2.7': [1003([{1: 5}, {1: 9}]), \"a\", IP'::1']}",
        std::map<ip_address, std::vector<any_of_them>>{
            {value_of<ip_address>("192.0.2.7"),
             {value_of<cbor::period>("1970-01-01T00:00:05Z/PT4S"), "a", value_of<ip_address>("::1")}}});
}

// The structure of a text is refused, and the place is the place of the fault.
void a_text_that_is_no_notation_is_an_error()
{
    is_an_error("[1", errc::unexpected_end, 2);
    is_an_error(R"("text)", errc::unexpected_end, 5);
    // Two items need a blank or a comma between them, and a fault in the last item drops all of them.
    is_an_error("[][]", errc::not_valid_edn, 2);
    is_an_error("1,,2", errc::not_valid_edn, 2);
    is_an_error(",1", errc::not_valid_edn, 0);
    is_an_error("{}\n{}\n{", errc::unexpected_end, 7);
    is_an_error("[[][]]", errc::not_valid_edn, 3);
    is_an_error("[1}", errc::not_valid_edn, 2);
    is_an_error("{1}", errc::not_valid_edn, 2);
    is_an_error("+1", errc::not_valid_edn, 0);
    is_an_error("[01]", errc::not_valid_edn, 1);
    is_an_error("// a comment\n1", errc::not_valid_edn, 1);
    is_an_error("simple(24)", errc::not_valid_edn, 7);
    is_an_error("hash'foo'", errc::not_valid_edn, 0);
    // No date of the calendar, no time of the day, a field that is missing, a second that does not leap.
    for (const std::string_view text :
         {"dt''", "dt'2026-02-29T00:00:00Z'", "dt'2026-13-01T00:00:00Z'", "dt'2026-1-01T00:00:00Z'",
          "dt'2026-01-01T24:00:00Z'", "dt'2026-01-01T00:60:00Z'", "dt'2026-01-01T00:00:61Z'",
          "dt'2026-01-01T00:00:60Z'", "dt'2026-01-01T00:00:00'", "dt'2026-01-01T00:00:00.Z'",
          "dt'2026-01-01 00:00:00Z'", "dt'2026-01-01T00:00:00+24:00'", "dt'2026-01-01T00:00:00Z '",
          "dt'2026-01-01'", "dt<<1>>", "dt<<'2026-01-01T00:00:00Z', 'Z'>>"})
        is_an_error(text, errc::not_valid_edn, 0);
    is_an_error("dt'1970-01-01T00:00:00." + std::string(400, '0') + "1Z'", errc::result_out_of_range, 0);
    // A field that is missing or too large, two gaps, a gap of no group, and a prefix that drops a bit.
    for (const std::string_view text : {"ip''",
                                        "ip'192.0.2'",
                                        "ip'192.0.2.1.1'",
                                        "ip'192.0.2.256'",
                                        "ip'192.0.02.1'",
                                        "ip'192.0.2.'",
                                        "ip'1:2:3:4:5:6:7'",
                                        "ip'1:2:3:4:5:6:7:8:9'",
                                        "ip'1:2:3:4:5:6:7:8::'",
                                        "ip'1::2::3'",
                                        "ip'12345::'",
                                        "ip':::'",
                                        "ip'1:'",
                                        "ip':1::'",
                                        "ip'::1:'",
                                        "ip'::1.2.3'",
                                        "ip'1:2:3:4:5:6:7:1.2.3.4'",
                                        "ip'fe80::1%eth0'",
                                        "ip'192.0.2.0/33'",
                                        "ip'192.0.2.0/024'",
                                        "ip'192.0.2.0/'",
                                        "ip'192.0.2.0/256'",
                                        "ip'::/129'",
                                        "ip'192.0.2.42/24'",
                                        "ip'2001:db8:1233::/44'",
                                        "ip<<1>>"})
        is_an_error(text, errc::not_valid_edn, 0);
    is_an_error("h'0'", errc::not_valid_edn, 0);
    is_an_error("b64'AB'", errc::not_valid_edn, 0);
    is_an_error("t1<<h'ff'>>", errc::invalid_utf8, 0);
    is_an_error(R"("\ud800")", errc::not_valid_edn, 1);
    is_an_error("\"\xff\"", errc::invalid_utf8, 1);
    is_an_error("1e999", errc::result_out_of_range, 0);
    is_an_error("18446744073709551616(1)", errc::result_out_of_range, 0);
    constexpr std::size_t greatest_depth = 128;
    is_an_error(std::string(greatest_depth, '[') + "1", errc::unexpected_end, greatest_depth + 1);
    is_an_error(std::string(greatest_depth + 1, '['), errc::nested_too_deep, greatest_depth);
}

// A program reads JSON with it and gets its own type. JSON writes a price of 5 with no point.
struct offer {
    std::string make;
    double price;
    std::vector<double> ratings;
    std::optional<std::string> note;
    bool operator==(const offer &) const = default;
};
void json_becomes_a_struct()
{
    constexpr std::string_view json =
        R"({"make": "Fiat", "price": 5, "ratings": [1.5, 2, -3e2], "note": null})";
    bytes message;
    offer read{};
    check(bool{cbor::parse_edn(message, json).ec == errc{}}, json);
    check(bool{cbor::structs::decode(message, read).ec == errc{}}, json);
    check(read == offer{"Fiat", 5, {1.5, 2, -300}, std::nullopt}, json);
}

// A tool gets a message as characters from a pipe and shows a person one member of any kind.
void an_item_of_any_kind_is_shown()
{
    constexpr std::string_view notation = R"({"name": "ann", "size": [5, {"a": null}]})";
    std::vector<char> message;
    check(bool{cbor::parse_edn(message, notation).ec == errc{}}, notation);
    any_item found;
    const auto r = cbor::structs::at_path(std::as_const(message), found, "$.size");
    std::string text;
    const auto shown = cbor::diagnose(text, found);
    check(r && shown && text == R"([5, {"a": null}])", text);
}

// A tool walks over a map with keys of every kind. A peer may write one key in two widths, and then the key
// stands twice.
void a_map_with_keys_of_any_kind_is_read()
{
    constexpr std::string_view notation = R"({7: "seven", -1: [2], "a": null, h'ff': {}, [1, 2]: 1.5})";
    bytes message;
    check(bool{cbor::parse_edn(message, notation).ec == errc{}}, notation);
    std::map<any_item, any_item> pairs;
    const auto r = cbor::structs::decode(std::as_const(message), pairs);
    std::string shown;
    for (const auto &[key, value] : pairs) {
        const auto k = cbor::diagnose(shown, key);
        shown += '=';
        const auto v = cbor::diagnose(shown, value);
        shown += ' ';
        check(k && v, notation);
    }
    check(r && shown == R"(7="seven" -1=[2] h'ff'={} "a"=null [1, 2]=1.5 )", shown);
    bytes again;
    cbor::structs::encode(again, pairs);
    std::map<any_item, any_item> read_again;
    const auto second = cbor::structs::decode(std::as_const(again), read_again);
    check(second && read_again == pairs && again.size() == message.size(), notation);
    for (const std::string_view twice :
         {"{1: 0, 1_1: 0}", "{NaN: 0, NaN_3: 0}", "{0.0: 0, -0.0_2: 0}", R"({"a": 0, "a"_1: 0})",
          "{[1, 'b']: 0, [1_0, 'b'_1]: 0}", "{1(5): 0, 1_0(5): 0}"}) {
        bytes two_widths;
        check(bool{cbor::parse_edn(two_widths, twice).ec == errc{}}, twice);
        std::map<any_item, int> read;
        check(cbor::structs::decode(std::as_const(two_widths), read).ec == errc::duplicate_key &&
                  read.empty(),
              twice);
    }
    for (const std::string_view two_keys : {"{1: 0, 1.0: 0}", "{'a': 0, \"a\": 0}", "{1: 0, 1(1): 0}"}) {
        bytes one_width;
        check(bool{cbor::parse_edn(one_width, two_keys).ec == errc{}}, two_keys);
        std::map<any_item, int> read;
        check(cbor::structs::decode(std::as_const(one_width), read).ec == errc{} && read.size() == 2,
              two_keys);
    }
}

// A person reads the name of the error and what it means, not its number.
void each_error_has_a_name_and_a_meaning()
{
    constexpr std::array<std::pair<errc, std::string_view>, 15> names{{
        {errc::not_well_formed, "not_well_formed"},
        {errc::unexpected_end, "unexpected_end"},
        {errc::incorrect_type, "incorrect_type"},
        {errc::result_out_of_range, "result_out_of_range"},
        {errc::indefinite_length, "indefinite_length"},
        {errc::duplicate_key, "duplicate_key"},
        {errc::path_not_found, "path_not_found"},
        {errc::key_not_found, "key_not_found"},
        {errc::value_too_large, "value_too_large"},
        {errc::invalid_utf8, "invalid_utf8"},
        {errc::nested_too_deep, "nested_too_deep"},
        {errc::shared_value_not_supported, "shared_value_not_supported"},
        {errc::not_valid_path, "not_valid_path"},
        {errc::not_valid_edn, "not_valid_edn"},
        {errc::invalid_argument, "invalid_argument"},
    }};
    for (const auto &[code, name] : names) {
        const std::error_code error = code;
        const std::string text = error.message();
        check(error && text.starts_with(std::string{name} + ": ") && text.size() > name.size() + 2, name);
    }
    check(!make_error_code(errc{}), "a success is no error");
    const std::string path_not_found = make_error_code(errc::path_not_found).message();
    check(path_not_found == "path_not_found: the message has no item at the path", path_not_found);
}

// A log has one object in each line. The program reads one after the other until the message ends.
void a_text_with_several_items_is_read()
{
    for (const std::string_view text : {"1 2 3", "1, 2, 3", "1,2,3,", "\n1\n2\n3\n", "1/a/2 #b\n3 "}) {
        bytes message;
        const auto whole = cbor::parse_edn(message, text);
        check(whole && whole.offset == text.size(), text);
        std::vector<int> numbers;
        std::span<const std::byte> rest{message};
        while (!rest.empty()) {
            int number = 0;
            const auto one = cbor::structs::decode(rest, number);
            if (!one)
                break;
            numbers.push_back(number);
            rest = rest.subspan(one.offset);
        }
        check(numbers == std::vector{1, 2, 3}, text);
    }
    for (const std::string_view text : {"", " \n", "/no item/"}) {
        bytes message;
        const auto whole = cbor::parse_edn(message, text);
        check(whole && whole.offset == text.size() && message.empty(), text);
    }
}

// A name in a path may hold the escapes of RFC 9535, table 4. The message also has a key that looks like the
// path before its escape is read, and nobody may take that key.
template <cbor::path_expression Path> void the_path_names(std::string_view key)
{
    bytes message;
    cbor::structs::encode(message, std::map<std::string, int>{{"a\\n", 1}, {std::string{key}, 2}});
    int of_the_template = 0;
    int of_the_text = 0;
    const auto a = cbor::structs::at_path<Path>(message, of_the_template);
    const auto b = cbor::structs::at_path(message, of_the_text, Path.view());
    check(a && b && a.offset == b.offset && of_the_template == 2 && of_the_text == 2, Path.view());
}
void a_name_in_a_path_holds_escapes()
{
    the_path_names<R"($['a\n'])">("a\n");
    the_path_names<R"($["\b\t\n\f\r"])">("\b\t\n\f\r");
    the_path_names<R"($['\'\/\\"'])">(R"('/\")");
    the_path_names<R"($["\"'"])">(R"("')");
    the_path_names<R"($['\u00fC\ud83D\uDE00!'])">("ü😀!");
    the_path_names<"$['ü']">("ü");
    bytes message;
    cbor::structs::encode(message, std::map<std::string, int>{{"\n\n", 1}, {"", 2}});
    int value = 0;
    const auto longer = cbor::structs::at_path(message, value, R"($['\n'])");
    check(longer.ec == errc::path_not_found, "a key that is longer than the name");
    const auto of_nothing = cbor::structs::at_path(bytes{}, value, "$");
    check(of_nothing.ec == errc::unexpected_end && of_nothing.offset == 0, "a message with no item");
}

// A person writes a file by hand, and the program wants one item of it. The text says it in each form that
// the notation has, and the answer is the one that the message of this text gives.
template <class T> void the_text_gives_what_its_message_gives(std::string_view text, std::string_view path)
{
    bytes message;
    T of_the_text{};
    T of_the_message{};
    const auto whole = cbor::parse_edn(message, text);
    const auto a = cbor::edn::at_path(text, of_the_text, path);
    const auto b = cbor::structs::at_path(message, of_the_message, path);
    check(whole && a.ec == b.ec && of_the_text == of_the_message, text);
}
void a_path_reads_an_item_of_a_text()
{
    constexpr std::array<std::pair<std::string_view, std::string_view>, 27> texts{{
        {R"({"a": IP'192.0.2.0/24'})", "$.a[0]"},
        {R"({"a": IP'192.0.2.0/24'})", "$.a.b"},
        {R"({"a": 1(5)})", "$.a[1]"},
        {R"({"a": 1, "b": [2, 3]})", "$.b[1]"},
        {R"({"a": 1 "b": [2 3]})", "$.b[-2]"},
        {R"({"a": "x", "b": "text"})", "$.b"},
        {R"({"\u0062": "\n"})", "$.b"},
        {R"({"b": "ü", 'b': 1})", "$['b']"},
        {R"({"x\"y": 6})", R"($['x"y'])"},
        {R"({7: "seven", -1: 3, 0x2: 9, 1(3): 4})", "$[7]"},
        {R"({7: "seven", -1: 3, 0x2: 9})", "$[2]"},
        {R"({7: "seven", -1: 3})", "$[-1]"},
        {R"({t1'b': 5})", "$.b"},
        {R"(100({"a": 32("}"), "b": 5}))", "$.b"},
        {"/ [ / {\"a\": 1(5) # ]\n , /* } */ \"b\": `\"]`}", "$.b"},
        {R"({_ "a": [_1 5, 6]})", "$.a[1]"},
        {R"({"a": <<1, [2]>>, "b": ``x`]``})", "$.b"},
        {R"(["a\\", "\"]", 5])", "$[2]"},
        {R"({"b": 1.5})", "$.b"},
        {R"({"b": -0.0})", "$.b"},
        {R"({"b": 300})", "$.b"},
        {R"({"b": true})", "$.b"},
        {R"({"b": null})", "$.b"},
        {R"({"b": 5e0})", "$.b"},
        {R"({"b": 5_2})", "$.b"},
        {R"([])", "$[0]"},
        {R"("text")", "$"},
    }};
    for (const auto &[text, path] : texts) {
        the_text_gives_what_its_message_gives<int>(text, path);
        the_text_gives_what_its_message_gives<std::uint8_t>(text, path);
        the_text_gives_what_its_message_gives<double>(text, path);
        the_text_gives_what_its_message_gives<bool>(text, path);
        the_text_gives_what_its_message_gives<std::string>(text, path);
        the_text_gives_what_its_message_gives<std::optional<std::string>>(text, path);
        the_text_gives_what_its_message_gives<std::vector<int>>(text, path);
    }
    constexpr std::string_view log = R"({"at": DT'2026-12-31T20:00:00Z', "car": {"make": "Fiat", "price": 5,
        "ratings": [1.5], "note": null}})";
    std::chrono::sys_seconds time;
    offer car{};
    check(cbor::edn::at_path(log, time, "$.at").ec == errc{} &&
              time == std::chrono::sys_days{std::chrono::December / 31 / 2026} + std::chrono::hours{20},
          log);
    check(cbor::edn::at_path(log, car, "$.car").ec == errc{} && car == offer{"Fiat", 5, {1.5}, std::nullopt},
          log);
    // The compiler knows the path here, and the program knows only which element it wants.
    constexpr std::string_view list = R"([{"id": 7}, {"id": 8}, {9223372036854775807: 9}])";
    int id = 0;
    check(cbor::edn::at_path<"$[1].id">(list, id).ec == errc{} && id == 8, list);
    check(cbor::edn::at_path<"$[{}]['id']">(list, id, 0).ec == errc{} && id == 7, list);
    check(cbor::edn::at_path<"$[{}].id">(list, id, -2).ec == errc{} && id == 8, list);
    constexpr std::uint64_t above_each_index = std::numeric_limits<std::uint64_t>::max();
    check(cbor::edn::at_path<"$[{}]">(list, id, above_each_index).ec == errc::path_not_found && id == 0,
          list);
    check(cbor::edn::at_path<"$[2][{}]">(list, id, above_each_index).ec == errc::path_not_found, list);
}

// A program has the text in the type that its source gave it, such as a file, a socket or a library for
// texts. It does not convert it, and a text that is no EDN is an error in each type.
template <class Text> void a_text_of_this_type_is_read(const Text &text, std::string_view name)
{
    bytes message;
    int of_the_message = 0;
    int of_the_text = 0;
    int by_the_template = 0;
    const auto whole = cbor::parse_edn(message, text);
    const auto a = cbor::structs::at_path(message, of_the_message, "$.b");
    const auto b = cbor::edn::at_path(text, of_the_text, "$.b");
    const auto c = cbor::edn::at_path<"$.b">(text, by_the_template);
    check(whole && a && b && c && of_the_message == 7 && of_the_text == 7 && by_the_template == 7, name);
}
void a_text_of_each_type_is_read()
{
    constexpr std::string_view text = R"({"a": "ü", "b": 7})";
    std::vector<std::byte> as_bytes(text.size());
    std::ranges::transform(text, as_bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
    const std::vector<unsigned char> as_octets(text.begin(), text.end());
    const std::u8string as_utf8(text.begin(), text.end());
    a_text_of_this_type_is_read(std::string{text}, "std::string");
    a_text_of_this_type_is_read(text, "std::string_view");
    a_text_of_this_type_is_read(R"({"a": "ü", "b": 7})", "a literal");
    a_text_of_this_type_is_read(std::vector<char>(text.begin(), text.end()), "std::vector<char>");
    a_text_of_this_type_is_read(as_utf8, "std::u8string");
    a_text_of_this_type_is_read(std::u8string_view{as_utf8}, "std::u8string_view");
    a_text_of_this_type_is_read(std::vector<char8_t>(text.begin(), text.end()), "std::vector<char8_t>");
    a_text_of_this_type_is_read(u8R"({"a": "ü", "b": 7})", "a literal of UTF-8");
    a_text_of_this_type_is_read(as_bytes, "std::vector<std::byte>");
    a_text_of_this_type_is_read(std::span{as_bytes}, "std::span<std::byte>");
    a_text_of_this_type_is_read(as_octets, "std::vector<unsigned char>");
    bytes message;
    int value = 5;
    cbor::structs::encode(message, std::map<std::string, int>{{"b", 7}});
    const auto no_text = cbor::edn::at_path(message, value, "$.b");
    bytes nothing;
    const auto parsed = cbor::parse_edn(nothing, message);
    check(no_text.ec == errc::invalid_utf8 && parsed.ec == errc::invalid_utf8 && value == 0,
          "a CBOR message is no EDN");
}

// The person who wrote the file has to find the place that is wrong, and the value of an earlier call must
// not look like the answer.
void a_path_names_the_fault_of_a_text()
{
    struct fault {
        std::string_view text;
        std::string_view path;
        cbor::decode_result expected;
    };
    const std::string deep = std::string(131, '[') + std::string(131, ']');
    const std::array<fault, 21> faults{{
        {R"({"a": 1})", "$.b", {0, errc::path_not_found}},
        {R"( {"a": [1, 2]})", "$.a[2]", {7, errc::path_not_found}},
        {R"([1])", "$.a", {0, errc::path_not_found}},
        {R"({"a": 1})", "$.a.b", {6, errc::incorrect_type}},
        {R"({"a": "x"})", "$.a", {6, errc::incorrect_type}},
        {R"({"a": 99999999999})", "$.a", {6, errc::result_out_of_range}},
        {R"({"a": 007})", "$.a", {6, errc::not_valid_edn}},
        {R"({"a": [1, 07]})", "$.a", {10, errc::not_valid_edn}},
        {R"({"a" 1, "b": 2})", "$.b", {5, errc::not_valid_edn}},
        {R"({"a": [1}, "b": 2})", "$.b", {8, errc::not_valid_edn}},
        {R"({"a": "x)", "$.b", {8, errc::unexpected_end}},
        {R"([1, 2)", "$[5]", {5, errc::unexpected_end}},
        {"", "$", {0, errc::unexpected_end}},
        {"// two /", "$", {1, errc::not_valid_edn}},
        {deep, "$[1]", {128, errc::nested_too_deep}},
        {"[-]", "$[0]", {2, errc::not_valid_edn}},
        {"[5_]", "$[0]", {2, errc::not_valid_edn}},
        {"[/ \xff / 1]", "$[0]", {3, errc::invalid_utf8}},
        {R"({"b": 29(0)})", "$.b[0]", {6, errc::shared_value_not_supported}},
        {"1", "$.", {2, errc::not_valid_path}},
        {"1", "$[*]", {1, errc::not_valid_path}},
    }};
    for (const fault &one : faults) {
        int value = 5;
        const auto read = cbor::edn::at_path(one.text, value, one.path);
        const std::string found = std::string{one.text} + " " + std::to_string(read.offset) + " " +
                                  cbor::make_error_code(read.ec).message();
        check(read.ec == one.expected.ec && read.offset == one.expected.offset && value == 0, found);
    }
}

// A program reads a file into its own types and never sees CBOR.
void a_text_becomes_a_value_of_each_type()
{
    const auto reads = [](std::string_view text, auto expected) {
        auto value = decltype(expected){};
        const auto read = cbor::structs::parse_edn(text, value);
        check(read && read.offset == text.size() && value == expected, text);
    };
    using namespace std::chrono;
    reads(R"({"make": "Fiat", "price": 5, "ratings": [1.5, 2, -3e2], "note": null})",
          offer{"Fiat", 5, {1.5, 2, -300}, std::nullopt});
    reads(" -7 ", -7);
    reads("1.5", 1.5);
    reads("true", true);
    reads(R"("a\n\u00fc")", std::string{"a\nü"});
    reads("[1, 2]", std::vector{1, 2});
    reads("DT'2026-12-31T20:00:00Z'", sys_seconds{sys_days{December / 31 / 2026} + 20h});
    cbor::ip_address address;
    const auto of_the_address = cbor::from_chars("192.0.2.42", address);
    check(bool{of_the_address.ec == errc{}}, "an address");
    reads("IP'192.0.2.42'", address);
}

// A log has one object in each line. The offset leads from one to the next, and a fault gives the error and
// the place that parse_edn gives.
void each_item_of_a_text_is_parsed()
{
    constexpr std::string_view log = "{\"id\": 1}\n{\"id\": 2}, [3] / end /\n";
    cbor::owning<cbor::data_item<std::byte>> item;
    std::string shown;
    for (std::size_t offset = 0; offset < log.size();) {
        const auto one = cbor::edn::parse(log.substr(offset), item);
        const auto as_text = cbor::diagnose(shown, *item);
        shown += ';';
        check(one && as_text, log);
        if (!one)
            break;
        offset += one.offset;
    }
    check(shown == R"({"id": 1};{"id": 2};[3];)", shown);
    for (const std::string_view text :
         {"", " / no item / ", "[1, 07]", "[1}", "\"a\"\"b\"", "{\"a\": 1}}", "h'0'", "[", "\xff"}) {
        bytes message;
        const auto whole = cbor::parse_edn(message, text);
        const auto expected = whole ? cbor::decode_result{text.size(), errc::unexpected_end} : whole;
        std::vector<int> numbers{5};
        const auto as_a_vector = cbor::structs::parse_edn(text, numbers);
        const auto as_an_item = cbor::edn::parse(text, item);
        check(as_a_vector.ec == expected.ec && as_a_vector.offset == expected.offset && numbers.empty(),
              text);
        check(as_an_item.ec == expected.ec && as_an_item.offset == expected.offset && (*item).empty(), text);
    }
}

// The notation has more items than JSON: a tag, a byte string, an address, a time, an integer of any size.
// Each of them meets each type here, and the two ways to the value agree on the value and on the error.
template <class T> void each_rare_item_gives_what_its_message_gives()
{
    constexpr std::array<std::string_view, 34> texts{"1(5)",
                                                     "1(5.5)",
                                                     "1_0(5)",
                                                     "0(\"2026-12-17T05:00:00.5Z\")",
                                                     "DT'2026-12-31T20:00:00Z'",
                                                     "1001({1: 5, -3: 7, \"a\": [1, {2: 3}]})",
                                                     "1001([1])",
                                                     "4711(\"a\\nb\")",
                                                     "4711( 7 /c/ )",
                                                     "4711(7",
                                                     "52(h'0a000001')",
                                                     "IP'10.0.0.0/8'",
                                                     "ip'10.0.0.0/8'",
                                                     "54([32, h'20010db8'])",
                                                     "h'0102'",
                                                     "b1<<'a', h'00', \"c\">>",
                                                     "b1<<[1]>>",
                                                     "h<<\"0102\">>",
                                                     "<<1, [2]>>",
                                                     "float'3f800000'",
                                                     "b64'AQI='",
                                                     "64(h'0102')",
                                                     "85(h'0000803f')",
                                                     "258([\"a\", \"b\"])",
                                                     "258([\"a\", \"a\"])",
                                                     "18446744073709551615",
                                                     "18446744073709551616",
                                                     "-18446744073709551617",
                                                     "simple(22)",
                                                     "simple(7)",
                                                     "55799([1, 2])",
                                                     "28(1)",
                                                     "[1(5), DT'2026-12-31T20:00:00Z']",
                                                     "[\"a\", h'00', IP'::1']"};
    for (const std::string_view text : texts) {
        bytes message;
        T of_the_text{};
        T of_the_message{};
        const auto whole = cbor::parse_edn(message, text);
        const auto a = cbor::structs::parse_edn(text, of_the_text);
        const auto b = whole ? cbor::structs::decode(message, of_the_message) : whole;
        check(a.ec == b.ec && of_the_text == of_the_message, text);
    }
}
void an_item_that_json_does_not_have_is_read()
{
    using namespace std::chrono;
    each_rare_item_gives_what_its_message_gives<sys_seconds>();
    each_rare_item_gives_what_its_message_gives<sys_time<milliseconds>>();
    each_rare_item_gives_what_its_message_gives<cbor::ip_address>();
    each_rare_item_gives_what_its_message_gives<cbor::ip_network>();
    each_rare_item_gives_what_its_message_gives<cbor::tagged_item<std::string, 4711>>();
    each_rare_item_gives_what_its_message_gives<cbor::tagged_item<int, cbor::optional_tag{4711}>>();
    each_rare_item_gives_what_its_message_gives<bytes>();
    each_rare_item_gives_what_its_message_gives<std::array<std::byte, 2>>();
    each_rare_item_gives_what_its_message_gives<std::vector<std::uint8_t>>();
    each_rare_item_gives_what_its_message_gives<std::vector<float>>();
    each_rare_item_gives_what_its_message_gives<std::set<std::string>>();
    each_rare_item_gives_what_its_message_gives<std::vector<sys_seconds>>();
    each_rare_item_gives_what_its_message_gives<double>();
    each_rare_item_gives_what_its_message_gives<std::uint64_t>();
#if defined(__SIZEOF_INT128__)
    each_rare_item_gives_what_its_message_gives<signed_128>();
#endif
    each_rare_item_gives_what_its_message_gives<
        std::variant<sys_seconds, std::string, cbor::ip_address, std::vector<std::optional<int>>>>();
}

// A sender nests a long list in tags and in lists, and each level meets the whole rest of the text. The value
// is right at each length of the list, with and without a fault at its end.
void a_long_list_in_several_levels_is_read()
{
    constexpr std::size_t count_of_the_tags = 100;
    std::string tags;
    for (std::size_t i = 0; i < count_of_the_tags; ++i)
        tags += "55799(";
    for (const std::size_t count : {1U, 50U, 100U, 2000U}) {
        std::string list;
        for (std::size_t i = 0; i < count; ++i)
            list += "1(5), ";
        const std::vector<std::chrono::sys_seconds> expected(
            count, std::chrono::sys_seconds{std::chrono::seconds{5}});
        std::vector<std::chrono::sys_seconds> times;
        const auto in_tags =
            cbor::structs::parse_edn(tags + "[" + list + "]" + std::string(count_of_the_tags, ')'), times);
        check(in_tags && times == expected, "a list in tags");
        std::vector<std::vector<std::vector<std::chrono::sys_seconds>>> nested;
        const auto in_lists = cbor::structs::parse_edn("[_ [_ [_ " + list + "]]]", nested);
        check(in_lists && nested.size() == 1 && nested.front().size() == 1 &&
                  nested.front().front() == expected,
              "a list in lists");
        const auto a_fault = cbor::structs::parse_edn("[[[" + list + "\"x\"]]]", nested);
        check(a_fault.ec == errc::incorrect_type && nested.empty(), "a fault at the end");
    }
}

// A text goes into a value with no message between them, and the message says what the value has to be.
void a_text_gives_the_value_of_its_message()
{
    using null_or_integer = std::optional<std::variant<std::nullptr_t, int>>;
    std::vector<null_or_integer> nulls;
    check(cbor::structs::parse_edn("[simple(22), null, 3]", nulls).ec == errc{} &&
              nulls == std::vector<null_or_integer>{std::nullopt, std::nullopt, 3},
          "two forms of null");
    std::tuple<> nothing;
    check(cbor::structs::parse_edn("[,]", nothing).ec == errc::not_valid_edn, "a comma with no item");
    offer skipped;
    check(cbor::structs::parse_edn(R"({"none": [{"a": [1.5, "\n"]}, h'00'], "of": {}})", skipped).ec ==
              cbor::structs::parse_edn("{}", skipped).ec,
          "members that the struct does not have");
}

// The limit of a resource holds for the elements of a list, so a list takes its memory once.
void a_list_takes_the_memory_of_a_resource_once()
{
    constexpr std::size_t count = 500;
    std::array<std::byte, count * sizeof(std::int64_t) + alignof(std::int64_t)> room{};
    std::pmr::monotonic_buffer_resource limit{room.data(), room.size(), std::pmr::null_memory_resource()};
    std::pmr::vector<std::int64_t> values{&limit};
    std::string text{"["};
    for (std::size_t i = 0; i < count; ++i)
        text += "7,";
    text += ']';
    check(cbor::structs::parse_edn(text, values).ec == errc{} && values.size() == count,
          "a list with a limit");
}

// A program reads a text into the object that holds the text. The text ends when the value takes its place,
// so everything about the text is known before.
struct with_a_member_that_stays_out {
    int id = 0;
    std::string note;
};
} // namespace
CBOR_DEFINE_TYPE_MEMBERS(with_a_member_that_stays_out, cbor::untagged, id);
namespace
{
void a_text_that_lies_in_the_value_is_read()
{
    constexpr std::string_view with_a_fault = R"(["a long text that stands on the heap", 07])";
    bytes message;
    const auto expected = cbor::parse_edn(message, with_a_fault);
    std::vector<std::string> values{std::string{with_a_fault}};
    const auto a_fault = cbor::structs::parse_edn(values.front(), values);
    check(a_fault.ec == errc::not_valid_edn && a_fault.offset == expected.offset && values.empty(),
          "a fault");
    values = {R"(["a long text that stands on the heap", "b"])"};
    const auto a_success = cbor::structs::parse_edn(values.front(), values);
    check(a_success && values.size() == 2, "a success");
    std::string value{with_a_fault};
    check(cbor::edn::at_path(value, value, "$").offset == expected.offset && value.empty(), "a path");

    // The library cannot see a member that the description leaves out, and a list ends its objects.
    std::vector<with_a_member_that_stays_out> listed(2);
    listed.back().note = R"([{"id": 1}] / a comment that puts the text on the heap / , 2)";
    const std::size_t place_of_the_next = listed.back().note.size() - 1;
    const auto in_a_note = cbor::structs::parse_edn(listed.back().note, listed);
    check(in_a_note && in_a_note.offset == place_of_the_next && listed.size() == 1 && listed.front().id == 1,
          "a member that stays out");

    cbor::owning<cbor::data_item<char>, std::vector<char>> item;
    check(bool{cbor::edn::parse("'[1, 2]'", item).ec == errc{}}, "a text in a message");
#if defined(__cpp_exceptions)
    const std::string_view inside = std::string_view{*item}.substr(1);
    bool is_refused = false;
    try {
        std::ignore = cbor::edn::parse(inside, item);
    } catch (const std::invalid_argument &) {
        is_refused = true;
    }
    check(is_refused && inside == "[1, 2]" && std::string_view{*item}.size() == inside.size() + 1,
          "the message stays");
#endif
}

// A text with an escape is no part of the notation, so a view could not show it.
template <class T>
concept value_of_a_text = requires(std::string_view text, T value) { cbor::structs::parse_edn(text, value); };
static_assert(value_of_a_text<offer> && !value_of_a_text<std::string_view> &&
              !value_of_a_text<cbor::data_item<std::byte>>);
template <class T>
concept item_of_a_text = requires(std::string_view text, T value) { cbor::edn::at_path(text, value, "$"); };
static_assert(item_of_a_text<std::string> && !item_of_a_text<std::string_view> &&
              !item_of_a_text<std::vector<std::string_view>>);

// A socket cuts a text at any place. Each cut into two blocks, and blocks of one character, give the message
// that the whole text gives.
void a_text_in_blocks_is_the_same_message()
{
    constexpr std::string_view text = R"({"name": "J\u00fcrgen ü", "n": [-1.5e3, 0x1F, true]} 12 simple(7)
/a comment/ <<1, 'it\'s'>> h'01 ff' `raw ] "` 1(24_1), DT'2026-12-30T16:00:00Z' # the end
)";
    bytes whole_message;
    const auto whole = cbor::parse_edn(whole_message, text);
    check(whole.ec == errc{}, text);
    for (const std::size_t place : std::views::iota(std::size_t{0}, text.size() + 1)) {
        cbor::edn_stream_parser parser;
        bytes message;
        const auto first = parser.write(message, text.substr(0, place));
        const auto second = parser.write(message, text.substr(place));
        const auto last = parser.finish(message);
        check(first && second && last && last.offset == text.size() && message == whole_message,
              text.substr(0, place));
    }
    cbor::edn_stream_parser parser;
    std::vector<char> message;
    for (const char c : text) {
        const auto one = parser.write(message, std::span{&c, 1});
        check(one.ec == errc{}, text);
    }
    const auto last = parser.finish(message);
    check(last && std::ranges::equal(std::as_bytes(std::span{message}), whole_message), text);
}

// A program answers each request when it is whole, and does not wait for the next one.
void an_item_of_a_stream_is_there_as_soon_as_it_is_whole()
{
    cbor::edn_stream_parser parser;
    bytes message;
    const auto open = parser.write(message, "[1, 2");
    check(open && message.empty(), "[1, 2");
    const auto closed = parser.write(message, "]");
    check(closed && !message.empty(), "[1, 2]");
    message.clear();
    const auto number = parser.write(message, " 12");
    check(number && message.empty(), "12");
    const auto line = parser.write(message, "3\n");
    int value = 0;
    const auto decoded = cbor::structs::decode(message, value);
    check(line && decoded && value == 123, "123");
}

// The items before a fault are good, and the place of the fault leads the user to it. A stream that ends
// inside of an item was cut off, and nobody may take that for a success.
void a_fault_in_a_stream_is_an_error()
{
    for (const std::string_view text : {"1 tru 2", "1 ]", "1 //", "1,,"}) {
        bytes whole_message;
        const auto whole = cbor::parse_edn(whole_message, text);
        cbor::edn_stream_parser parser;
        bytes message;
        for (const char c : text)
            static_cast<void>(parser.write(message, std::span{&c, 1}));
        const auto later = parser.write(message, "3 ");
        const auto last = parser.finish(message);
        check(!whole && later.ec == whole.ec && later.offset == whole.offset, text);
        check(last.ec == whole.ec && last.offset == whole.offset && message.size() == 1, text);
        const auto fresh = parser.write(message, "2 ");
        check(fresh && message.size() == 2, text);
    }
    for (const std::string_view text : {"[1", "\"a", "<<1", "h'0", "`a", "/a"}) {
        cbor::edn_stream_parser parser;
        bytes message;
        const auto open = parser.write(message, text);
        const auto last = parser.finish(message);
        check(open && last.ec == errc::unexpected_end && message.empty(), text);
    }
}

// The memory of the program is the only limit for an item that never ends.
void the_open_item_stands_in_the_memory_of_the_user()
{
    std::array<std::byte, 256> buffer;
    std::pmr::monotonic_buffer_resource memory{buffer.data(), buffer.size(),
                                               std::pmr::null_memory_resource()};
    cbor::edn_stream_parser parser{&memory};
    bytes message;
    const auto open = parser.write(message, "[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,");
    const auto closed = parser.write(message, "13]");
    check(open && closed && !message.empty(), "an item in the memory of the user");
}

// One object for many messages takes memory once, so the first message is as large as each later one.
void an_owning_keeps_its_memory_for_the_next_message()
{
    using texts = std::vector<std::string_view>;
    std::vector<char> message;
    cbor::structs::encode(message, texts{"one", "two", "three"});
    cbor::owning<texts, std::vector<char>> both;
    both.assign(message);
    const auto first = cbor::structs::decode(both);
    const auto *const elements = both->data();
    both.assign(message);
    const auto second = cbor::structs::decode(both);
    check(first && second && both->size() == 3 && both->data() == elements, "the elements stay in place");
    both.replace(both.extract());
    const auto third = cbor::structs::decode(both);
    check(third && both->back() == "three" && both->data() == elements, "the message moves out and in");
}

#if defined(__cpp_exceptions)
// The memory ends in the middle of a call. A program that catches the exception goes on with what it had
// before, and it can make the same call again.
template <class Call> bool throws_bad_alloc(Call call)
{
    try {
        call();
    } catch (const std::bad_alloc &) {
        return true;
    }
    return false;
}
void a_call_with_no_memory_left_changes_nothing()
{
    std::array<std::byte, 64> buffer;
    std::pmr::monotonic_buffer_resource memory{buffer.data(), buffer.size(),
                                               std::pmr::null_memory_resource()};
    const std::vector<std::string> texts(20, "a text of some length");
    bytes message;
    cbor::structs::encode(message, texts);

    std::pmr::vector<std::byte> destination({std::byte{1}, std::byte{2}}, &memory);
    const std::pmr::vector<std::byte> before = destination;
    const bool encode_throws = throws_bad_alloc([&] { cbor::structs::encode(destination, texts); });
    check(encode_throws && destination == before, "encode with no memory left");

    std::pmr::vector<std::pmr::string> value{&memory};
    check(throws_bad_alloc([&] { std::ignore = cbor::structs::decode(message, value); }),
          "decode with no memory left");

    std::array<std::byte, 64> buffer_of_the_parser;
    std::pmr::monotonic_buffer_resource memory_of_the_parser{
        buffer_of_the_parser.data(), buffer_of_the_parser.size(), std::pmr::null_memory_resource()};
    cbor::edn_stream_parser parser{&memory_of_the_parser};
    bytes read;
    const auto open = parser.write(read, "[1, ");
    const std::string many_blanks(1000, ' ');
    const bool write_throws = throws_bad_alloc([&] { std::ignore = parser.write(read, many_blanks); });
    const auto closed = parser.write(read, "2]");
    check(open && write_throws && closed && !read.empty(), "a stream with no memory left goes on");
}
#endif

// The memory resource of the value that the program gives is a hard limit, for each message.
void an_owning_takes_the_memory_that_the_program_gives()
{
    using texts = std::pmr::vector<std::string_view>;
    std::array<std::byte, 256> buffer;
    std::pmr::monotonic_buffer_resource memory{buffer.data(), buffer.size(),
                                               std::pmr::null_memory_resource()};
    bytes message;
    cbor::structs::encode(message, std::vector<std::string_view>{"one", "two"});
    cbor::owning<texts> both{message, texts{&memory}};
    const auto read = cbor::structs::decode(both);
    check(read && both->get_allocator().resource() == &memory, "the value takes the memory of the program");
    both.replace(message);
    const auto again = cbor::structs::decode(both);
    check(again && both->get_allocator().resource() == &memory, "the value keeps its resource");
}

// A buffer of characters holds more than a read put into it, so the user must say how much was read.
template <class Block>
concept block = requires(cbor::edn_stream_parser parser, bytes message, Block taken) {
    parser.write(message, static_cast<Block>(taken));
};
static_assert(block<std::string_view> && block<std::span<const char>> && block<std::span<std::byte>>);
static_assert(!block<char (&)[8]> && !block<std::byte (&)[8]>);

} // namespace

int main()
{
    the_examples_of_the_rfc_are_read_and_written();
    the_examples_of_the_draft_are_read();
    a_byte_string_that_is_a_text_is_written_as_one();
    a_time_is_read_and_written();
    an_address_is_read_and_written();
    each_tag_of_a_time_is_read();
    a_period_is_read();
    an_address_in_a_line_of_text_is_read();
    an_address_of_a_peer_is_read();
    a_text_that_is_no_notation_is_an_error();
    json_becomes_a_struct();
    each_error_has_a_name_and_a_meaning();
    an_item_of_any_kind_is_shown();
    a_map_with_keys_of_any_kind_is_read();
    a_text_with_several_items_is_read();
    a_name_in_a_path_holds_escapes();
    a_path_reads_an_item_of_a_text();
    a_text_of_each_type_is_read();
    a_text_becomes_a_value_of_each_type();
    each_item_of_a_text_is_parsed();
    an_item_that_json_does_not_have_is_read();
    a_long_list_in_several_levels_is_read();
    a_text_gives_the_value_of_its_message();
    a_list_takes_the_memory_of_a_resource_once();
    a_text_that_lies_in_the_value_is_read();
    a_path_names_the_fault_of_a_text();
    a_text_in_blocks_is_the_same_message();
    an_item_of_a_stream_is_there_as_soon_as_it_is_whole();
    a_fault_in_a_stream_is_an_error();
    the_open_item_stands_in_the_memory_of_the_user();
    an_owning_keeps_its_memory_for_the_next_message();
    an_owning_takes_the_memory_that_the_program_gives();
#if defined(__cpp_exceptions)
    a_call_with_no_memory_left_changes_nothing();
#endif
    return count_of_failures == 0 ? 0 : 1;
}
