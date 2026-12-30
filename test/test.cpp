// The tests of cbor::structs, cbor::schema and at_path pass when this file compiles. A read outside of the
// bytes, an overflow or a leak is no constant expression, so it does not compile either. The first part is
// the test vectors of RFC 8949, which the compiler reads from the text of the RFC: the examples of Appendix
// A, and the items of Appendix F that are not well-formed. The second part is what the declarations of the
// library promise. The third part is the diagnostic notation, and it passes when the program runs.
#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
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
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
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

// ---- The promises of the declarations ----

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

} // namespace
CBOR_DEFINE_TYPE(wheel, 2500);
CBOR_DEFINE_TYPE(car, 2501);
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
static_assert(is_no_path("$['a\\n']", 4));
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

template <class T> void all_are(const T &value, std::initializer_list<std::string_view> texts)
{
    for (const std::string_view text : texts) {
        bytes message = encoded(true);
        const auto r = cbor::parse_edn(message, text);
        check(r && r.offset == text.size() && message == joined(encoded(true), encoded(value)), text);
    }
}

void is_an_error(std::string_view text, errc code, std::size_t place)
{
    bytes message = encoded(true);
    const auto r = cbor::parse_edn(message, text);
    check(r.ec == code && r.offset == place && message == encoded(true), text);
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

// The structure of a text is refused, and the place is the place of the fault.
void a_text_that_is_no_notation_is_an_error()
{
    is_an_error("", errc::unexpected_end, 0);
    is_an_error("[1", errc::unexpected_end, 2);
    is_an_error(R"("text)", errc::unexpected_end, 5);
    is_an_error("1 2", errc::not_valid_edn, 2);
    is_an_error("[[][]]", errc::not_valid_edn, 3);
    is_an_error("[1}", errc::not_valid_edn, 2);
    is_an_error("{1}", errc::not_valid_edn, 2);
    is_an_error("+1", errc::not_valid_edn, 0);
    is_an_error("[01]", errc::not_valid_edn, 1);
    is_an_error("// a comment\n1", errc::not_valid_edn, 1);
    is_an_error("simple(24)", errc::not_valid_edn, 7);
    is_an_error("dt'2013-03-21T20:04:00Z'", errc::not_valid_edn, 0);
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

} // namespace

int main()
{
    the_examples_of_the_rfc_are_read_and_written();
    the_examples_of_the_draft_are_read();
    a_text_that_is_no_notation_is_an_error();
    json_becomes_a_struct();
    return count_of_failures == 0 ? 0 : 1;
}
