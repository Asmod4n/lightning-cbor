// RFC 8949, Appendix F, lists items that are not well-formed. Each one is an error of cbor::doc_end, and of
// the read of a type where the head itself is wrong. cbor::doc_end finds the end of a whole item, which is
// the start of the next item of a CBOR sequence (RFC 8742).
#include "appendix_a.hpp"
#include "ways.hpp"

#include <cbor/doc_end.hpp>

#include <charconv>
#include <chrono>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace
{

using cbor::doc_end;
using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::structs_refuse;

struct one_number {
    std::uint8_t number;
    bool operator==(const one_number &) const = default;
};

struct list_of_appendix_f {
    std::string title;
    bool is_a_syntax_error;
    std::vector<bytes> items;
};

// Appendix F.1 gives each list as a title that ends with a colon, then items in hex with commas between them.
// The lists before "Subkind 1" have too little data, and the lists from there on are syntax errors.
std::vector<list_of_appendix_f> lists_of_appendix_f()
{
    std::ifstream text{RFC8949_TEXT};
    std::string line;
    while (std::getline(text, line) && !line.contains("End of input in a head:"))
        ;
    std::string words = line;
    while (std::getline(text, line) && !line.starts_with("Appendix G."))
        words += line + ' ';
    std::vector<list_of_appendix_f> lists;
    std::string title;
    bool is_a_syntax_error = false;
    bytes item;
    std::istringstream stream{words};
    for (std::string word; stream >> word;) {
        const std::size_t digits_of_a_byte = 2;
        const int base_of_hex = 16;
        const std::string_view digits = std::string_view{word}.substr(0, digits_of_a_byte);
        unsigned value = 0;
        const char *const end = std::to_address(digits.end());
        const bool is_a_byte =
            title.empty() && digits.size() == digits_of_a_byte && word.size() <= digits_of_a_byte + 1 &&
            std::from_chars(std::to_address(digits.begin()), end, value, base_of_hex).ptr == end;
        if (is_a_byte)
            item.push_back(static_cast<std::byte>(value));
        if (!item.empty() && (!is_a_byte || word.ends_with(',')))
            lists.back().items.push_back(std::exchange(item, {}));
        if (is_a_byte)
            continue;
        title += word + ' ';
        is_a_syntax_error = is_a_syntax_error || title.contains("Subkind 1");
        if (word.ends_with(':'))
            lists.push_back({std::exchange(title, {}), is_a_syntax_error, {}});
    }
    if (!item.empty())
        lists.back().items.push_back(item);
    std::erase_if(lists, [](const list_of_appendix_f &list) { return list.items.empty(); });
    return lists;
}

// A head of another major type with the argument of this unsigned integer (RFC 8949, section 3).
bytes head(unsigned major_type, std::uint64_t argument)
{
    const unsigned bits_of_the_argument = 5;
    bytes item = encoded(argument);
    item.front() |= static_cast<std::byte>(major_type << bits_of_the_argument);
    return item;
}
bool states_no_length(const bytes &item)
{
    // The additional information 31 in a head of the major types 2 to 5.
    const unsigned initial_byte = std::to_integer<unsigned>(item.front());
    return initial_byte % 32 == 31 && initial_byte / 32 >= 2 && initial_byte / 32 <= 5;
}

bool ends_at(const bytes &whole, errc code, std::size_t place)
{
    const cbor::decode_result r = doc_end(whole);
    return r.ec == code && r.offset == place;
}

static_assert(ways::is_a_success(doc_end(encoded(std::tuple<int, bool>{1, true}))));

} // namespace

TEST_CASE("each item of RFC 8949 Appendix F is refused")
{
    const std::vector<list_of_appendix_f> lists = lists_of_appendix_f();
    REQUIRE(lists.size() == 14);
    std::size_t wrong_heads = 0;
    for (const list_of_appendix_f &list : lists) {
        CAPTURE(list.title);
        for (const bytes &item : list.items) {
            CAPTURE(std::to_integer<unsigned>(item.front()));
            const bool has_no_length = list.title.contains("Indefinite-length") || states_no_length(item);
            CHECK(doc_end(item).ec == (has_no_length            ? errc::indefinite_length
                                       : list.is_a_syntax_error ? errc::not_well_formed
                                                                : errc::unexpected_end));
            if (!list.title.contains("Reserved"))
                continue;
            // The head is wrong, so the read of each type refuses it, and so does a read that only passes the
            // item.
            ++wrong_heads;
            structs_refuse<std::uint64_t>(item, errc::not_well_formed, 0);
            structs_refuse<std::int32_t>(item, errc::not_well_formed, 0);
            structs_refuse<double>(item, errc::not_well_formed, 0);
            structs_refuse<bool>(item, errc::not_well_formed, 0);
            structs_refuse<std::string>(item, errc::not_well_formed, 0);
            structs_refuse<bytes>(item, errc::not_well_formed, 0);
            structs_refuse<std::vector<std::string>>(item, errc::not_well_formed, 0);
            structs_refuse<std::map<std::string, std::string>>(item, errc::not_well_formed, 0);
            structs_refuse<std::optional<std::uint8_t>>(item, errc::not_well_formed, 0);
            structs_refuse<cbor::tagged_item<std::uint32_t, 1705>>(item, errc::not_well_formed, 0);
            std::uint8_t behind = 7;
            const auto passed = cbor::structs::at_path<"$[2]">(ways::between_two_numbers(item), behind);
            CHECK(passed.ec == errc::not_well_formed);
            CHECK(passed.offset == ways::place_of_the_second_item);
            const bytes one_pair = encoded(std::map<std::uint8_t, std::uint8_t>{{1, 1}});
            structs_refuse<one_number>(
                ways::joined(std::span{one_pair}.first(1), item, std::span{one_pair}.last(1)),
                errc::not_well_formed, 1);
        }
    }
    // Three reserved values in each of the eight major types, and four simple values in two bytes.
    CHECK(wrong_heads == 3 * 8 + 4);
}

TEST_CASE("cbor::doc_end gives the size of an item, and the end of the bytes for each cut")
{
    for (const example &row : examples_of_appendix_a()) {
        CAPTURE(row.diagnostic);
        if (row.diagnostic.contains('_')) {
            CHECK(doc_end(row.encoded).ec == errc::indefinite_length);
            continue;
        }
        CHECK(ends_at(row.encoded, errc{}, row.encoded.size()));
        CHECK(ends_at(ways::joined(row.encoded, row.encoded), errc{}, row.encoded.size()));
        for (std::size_t count = 0; count < row.encoded.size(); ++count)
            CHECK(ends_at(ways::the_first(count, row.encoded), errc::unexpected_end, count));
    }
    // The items inside have no bytes. An item of 100000 levels needs no stack.
    for (const unsigned major_type : {2U, 3U, 4U, 5U}) {
        const bytes claim =
            ways::joined(head(major_type, std::numeric_limits<std::uint64_t>::max()), encoded(1));
        CHECK(ends_at(claim, errc::unexpected_end, claim.size()));
    }
    const std::size_t depth = 100000;
    for (const bytes &level : {head(4, 1), head(6, 1), ways::joined(head(5, 1), encoded(1))}) {
        bytes nested;
        for (std::size_t i = 0; i < depth; ++i)
            nested.append_range(level);
        CHECK(ends_at(nested, errc::unexpected_end, nested.size()));
        nested.append_range(encoded(1));
        CHECK(ends_at(nested, errc{}, nested.size()));
    }
}
