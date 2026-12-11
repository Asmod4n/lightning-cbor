#include "appendix_a.hpp"

#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <limits>
#include <vector>

namespace
{

// The compiler follows a path at compile time. The item that the path names ends before the end of the
// bytes, so a cut after the item still reads the value, and a cut before its end is an unexpected end. No
// cut reads outside the bytes, or the static_assert would not be a constant expression. A std::map is not
// a type of a constant expression, so this proof nests arrays; the maps are read at run time below.
constexpr bool a_path_reads_its_item_from_every_cut()
{
    const std::vector<std::vector<std::string>> rows{{"a", "b"}, {"the item", "after the item"}, {"last"}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, rows);
    std::string_view whole;
    auto r = cbor::structs::at_path<"$[1][0]">(encoded, whole);
    if (!r || whole != "the item")
        return false;
    const std::size_t size_of_the_head_of_the_item = 1;
    const std::size_t end_of_the_item = r.offset + size_of_the_head_of_the_item + whole.size();
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::string_view item = "set before the call";
        auto cut = cbor::structs::at_path<"$[1][0]">(std::span{encoded}.first(kept), item);
        const bool reaches_the_item = kept >= end_of_the_item;
        if (reaches_the_item ? !cut || item != "the item" : cut || cut.ec != cbor::errc::unexpected_end || !item.empty())
            return false;
    }
    return true;
}
static_assert(a_path_reads_its_item_from_every_cut());

const example &the_example(std::string_view diagnostic)
{
    static const std::vector<example> examples = examples_of_appendix_a();
    for (const example &row : examples)
        if (row.diagnostic == diagnostic)
            return row;
    FAIL("RFC 8949 Appendix A has no example ", diagnostic);
    return examples.front();
}

}

// The examples of RFC 8949 Appendix A that nest arrays and maps. Each path names one item of an example, and
// the expectation is read from the diagnostic notation of the RFC.
TEST_CASE("a path reads one item of the nested examples of RFC 8949 Appendix A")
{
    std::uint64_t number = 0;
    std::string_view text;

    const example &nested_arrays = the_example("[1, [2, 3], [4, 5]]");
    auto first = cbor::structs::at_path<"$[0]">(nested_arrays.encoded, number);
    CHECK(first);
    CHECK(number == 1);
    auto inner = cbor::structs::at_path<"$[2][0]">(nested_arrays.encoded, number);
    CHECK(inner);
    CHECK(number == 4);
    auto from_the_end = cbor::structs::at_path<"$[-1][-1]">(nested_arrays.encoded, number);
    CHECK(from_the_end);
    CHECK(number == 5);

    const example &map_with_an_array = the_example("{\"a\": 1, \"b\": [2, 3]}");
    auto by_name = cbor::structs::at_path<"$.a">(map_with_an_array.encoded, number);
    CHECK(by_name);
    CHECK(number == 1);
    auto name_then_index = cbor::structs::at_path<"$.b[1]">(map_with_an_array.encoded, number);
    CHECK(name_then_index);
    CHECK(number == 3);
    auto in_brackets = cbor::structs::at_path<"$['b'][ 0 ]">(map_with_an_array.encoded, number);
    CHECK(in_brackets);
    CHECK(number == 2);

    const example &array_with_a_map = the_example("[\"a\", {\"b\": \"c\"}]");
    auto index_then_name = cbor::structs::at_path<"$[1].b">(array_with_a_map.encoded, text);
    CHECK(index_then_name);
    CHECK(text == "c");

    const example &integer_keys = the_example("{1: 2, 3: 4}");
    auto by_an_integer_key = cbor::structs::at_path<"$[3]">(integer_keys.encoded, number);
    CHECK(by_an_integer_key);
    CHECK(number == 4);

    const example &five_texts = the_example("{\"a\": \"A\", \"b\": \"B\", \"c\": \"C\", \"d\": \"D\", \"e\": \"E\"}");
    auto last_key = cbor::structs::at_path<"$[\"e\"]">(five_texts.encoded, text);
    CHECK(last_key);
    CHECK(text == "E");
    // The offset of a success is the place of the item: the last byte but one, before the text of one byte.
    CHECK(last_key.offset == five_texts.encoded.size() - 2);
}

// The declaration names an error for each way a path can miss: the result says which and where.
TEST_CASE("a path that does not reach an item gives the kind and the place of the error")
{
    const example &map_with_an_array = the_example("{\"a\": 1, \"b\": [2, 3]}");
    std::uint64_t number = 7;

    SUBCASE("a name that the map does not hold")
    {
        auto r = cbor::structs::at_path<"$.c">(map_with_an_array.encoded, number);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::path_not_found);
        CHECK(r.offset == 0);
        CHECK(number == 0);
    }
    SUBCASE("an index past the end of the array, from both sides")
    {
        auto past = cbor::structs::at_path<"$.b[2]">(map_with_an_array.encoded, number);
        CHECK_FALSE(past);
        CHECK(past.ec == cbor::errc::path_not_found);
        auto before = cbor::structs::at_path<"$.b[-3]">(map_with_an_array.encoded, number);
        CHECK_FALSE(before);
        CHECK(before.ec == cbor::errc::path_not_found);
        // The array is the last item: its head and two integers of one byte.
        CHECK(before.offset == map_with_an_array.encoded.size() - 3);
    }
    SUBCASE("a segment that steps into an item that holds nothing")
    {
        auto r = cbor::structs::at_path<"$.a.x">(map_with_an_array.encoded, number);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
    }
    SUBCASE("an item of another type than the value takes")
    {
        std::string_view text = "set before the call";
        auto r = cbor::structs::at_path<"$.a">(map_with_an_array.encoded, text);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::incorrect_type);
        CHECK(text.empty());
    }
}

// A path reads only up to its item, so bytes after the item are not checked. A negative key of a map is the
// case where CBOR can do more than JSON.
TEST_CASE("a path reads a negative integer key and no byte after its item")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::map<std::int32_t, std::string>{{-3, "minus three"}, {5, "five"}});
    std::string text;
    auto negative = cbor::structs::at_path<"$[-3]">(encoded, text);
    CHECK(negative);
    CHECK(text == "minus three");

    // The key zero is an unsigned integer, and the key minus one is the first negative one.
    std::vector<std::byte> around_zero;
    cbor::structs::encode(around_zero, std::map<std::int32_t, std::string>{{-1, "minus one"}, {0, "zero"}, {1, "one"}});
    auto zero = cbor::structs::at_path<"$[0]">(around_zero, text);
    CHECK(zero);
    CHECK(text == "zero");
    auto minus_one = cbor::structs::at_path<"$[-1]">(around_zero, text);
    CHECK(minus_one);
    CHECK(text == "minus one");
    auto no_such_key = cbor::structs::at_path<"$[2]">(around_zero, text);
    CHECK_FALSE(no_such_key);
    CHECK(no_such_key.ec == cbor::errc::path_not_found);
    text = "minus three";

    // The first value ends before the second pair, so a cut of the second pair does not reach the read.
    const std::size_t size_of_the_second_text = 1 + std::string_view{"five"}.size();
    auto cut = cbor::structs::at_path<"$[-3]">(std::span{encoded}.first(encoded.size() - size_of_the_second_text), text);
    CHECK(cut);
    CHECK(text == "minus three");
}

// The reader of any CBOR takes an index from an argument of the call too, where the query holds a pair of
// braces: for an element of an array, from the start and from the end, and the read fails for an index
// that names no element.
TEST_CASE("a pair of braces in a path takes its index from an argument of the call")
{
    const std::vector<std::vector<std::string>> rows{{"a", "b", "c"}, {}, {"d", "e"}};
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, rows);
    for (std::size_t row = 0; row < rows.size(); ++row) {
        for (std::size_t column = 0; column < rows[row].size(); ++column) {
            std::string value;
            auto r = cbor::structs::at_path<"$[{}][{}]">(encoded, value, row, column);
            CHECK(r);
            CHECK(value == rows[row][column]);
        }
    }
    std::string value;
    auto last = cbor::structs::at_path<"$[{}][{}]">(encoded, value, -1, -1);
    CHECK(last);
    CHECK(value == "e");
    auto with_a_written_index = cbor::structs::at_path<"$[0][{}]">(encoded, value, 2);
    CHECK(with_a_written_index);
    CHECK(value == "c");
    for (const std::int64_t outside : {std::int64_t{3}, std::int64_t{-4}, std::numeric_limits<std::int64_t>::min()}) {
        value = "kept";
        auto r = cbor::structs::at_path<"$[0][{}]">(encoded, value, outside);
        CHECK_FALSE(r);
        CHECK(r.ec == cbor::errc::path_not_found);
        CHECK(value.empty());
    }
    auto greatest = cbor::structs::at_path<"$[{}]">(encoded, value, std::numeric_limits<std::uint64_t>::max());
    CHECK_FALSE(greatest);
    CHECK(greatest.ec == cbor::errc::path_not_found);
}
