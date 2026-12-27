// RFC 8949, Appendix A, is the official list of examples. Each value goes through every way, and the bytes
// that the library writes are the bytes of the RFC. Each example is used, or it is refused.
#include "appendix_a.hpp"
#include "ways.hpp"

#include <chrono>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace
{

using cbor::structs::decode;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::structs_read;
using ways::structs_refuse;

struct five_texts {
    // The members stand in the reverse of the order of their keys, and the write gives the order of
    // section 4.2.1.
    std::string e, d, c, b, a;
    bool operator==(const five_texts &) const = default;
};
struct a_number_and_a_list {
    std::uint8_t a;
    std::pair<std::uint8_t, std::uint8_t> b;
    bool operator==(const a_number_and_a_list &) const = default;
};
struct one_text {
    std::string b;
    bool operator==(const one_text &) const = default;
};

class appendix
{
  public:
    // The shortest encoding of the examples with this diagnostic notation. The RFC gives an infinity in three
    // widths.
    const bytes &operator[](std::string_view diagnostic)
    {
        const example *shortest = nullptr;
        for (std::size_t i = 0; i < examples.size(); ++i)
            if (examples[i].diagnostic == diagnostic) {
                is_used[i] = true;
                if (shortest == nullptr || examples[i].encoded.size() < shortest->encoded.size())
                    shortest = &examples[i];
            }
        REQUIRE_MESSAGE(shortest != nullptr, "Appendix A has no example ", std::string{diagnostic});
        return shortest->encoded;
    }
    std::vector<example> examples = examples_of_appendix_a();
    std::vector<bool> is_used = std::vector<bool>(examples.size());
};

template <class... Ts> void each_type_writes(std::int64_t number, const bytes &expected)
{
    const auto one = [&]<class T>(T value) { CHECK(every_way(value) == expected); };
    (one(static_cast<Ts>(number)), ...);
}

} // namespace

TEST_CASE("each example of RFC 8949 Appendix A comes back through every way, with the bytes of the RFC")
{
    appendix rfc;
    for (const std::int64_t number : {0, 1, 10, 23, 24, 25, 100})
        each_type_writes<std::uint8_t, std::uint16_t, std::uint32_t, std::uint64_t, std::int8_t, std::int16_t,
                         std::int32_t, std::int64_t>(number, rfc[std::to_string(number)]);
    for (const std::int64_t number : {-1, -10, -100})
        each_type_writes<std::int8_t, std::int16_t, std::int32_t, std::int64_t>(number,
                                                                                rfc[std::to_string(number)]);
    each_type_writes<std::uint16_t, std::int16_t>(1000, rfc["1000"]);
    each_type_writes<std::int16_t, std::int64_t>(-1000, rfc["-1000"]);
    each_type_writes<std::uint32_t, std::int32_t>(1000000, rfc["1000000"]);
    each_type_writes<std::uint64_t, std::int64_t>(1000000000000, rfc["1000000000000"]);
    CHECK(every_way(std::numeric_limits<std::uint64_t>::max()) == rfc["18446744073709551615"]);
    structs_refuse<std::int64_t>(rfc["18446744073709551615"], cbor::errc::result_out_of_range, 0, 7);
    structs_refuse<std::int64_t>(rfc["-18446744073709551616"], cbor::errc::result_out_of_range, 0, 7);
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 unsigned_128;
    __extension__ typedef __int128 signed_128;
    const signed_128 two_to_the_64 = static_cast<signed_128>(1) << 64;
    CHECK(every_way_of_structs(static_cast<unsigned_128>(two_to_the_64)) == rfc["18446744073709551616"]);
    CHECK(every_way_of_structs(two_to_the_64) == rfc["18446744073709551616"]);
    CHECK(every_way_of_structs(-two_to_the_64) == rfc["-18446744073709551616"]);
    CHECK(every_way_of_structs(-two_to_the_64 - 1) == rfc["-18446744073709551617"]);
#else
    rfc["18446744073709551616"], rfc["-18446744073709551617"];
#endif

    for (const std::string_view number :
         {"0.0", "-0.0", "1.0", "1.5", "65504.0", "100000.0", "3.4028234663852886e+38",
          "5.960464477539063e-8", "0.00006103515625", "-4.0", "Infinity", "-Infinity", "NaN"}) {
        const double value =
            number == "NaN" ? std::numeric_limits<double>::quiet_NaN() : std::stod(std::string{number});
        CAPTURE(number);
        CHECK(every_way(value) == rfc[number]);
        CHECK(every_way(static_cast<float>(value)) == rfc[number]);
        for (const example &row : rfc.examples)
            if (row.diagnostic == number) {
                structs_read(row.encoded, value);
                structs_read(row.encoded, static_cast<float>(value));
            }
    }
    CHECK(every_way(1.1) == rfc["1.1"]);
    CHECK(every_way(-4.1) == rfc["-4.1"]);
    CHECK(every_way(1.0e+300) == rfc["1.0e+300"]);

    CHECK(every_way(false) == rfc["false"]);
    CHECK(every_way(true) == rfc["true"]);
    CHECK(every_way(nullptr) == rfc["null"]);
    CHECK(every_way_but_replace(std::optional<std::uint8_t>{}, {9}) == rfc["null"]);
    CHECK(every_way_of_structs(cbor::undefined) == rfc["undefined"]);
    CHECK(every_way_of_structs(cbor::simple_value{std::uint8_t{16}}) == rfc["simple(16)"]);
    CHECK(every_way_of_structs(cbor::simple_value{std::uint8_t{255}}) == rfc["simple(255)"]);

    const std::chrono::sys_seconds time{std::chrono::seconds{1363896240}};
    CHECK(every_way(time) == rfc["1(1363896240)"]);
    structs_refuse<std::chrono::sys_seconds>(rfc["1(1363896240.5)"], cbor::errc::result_out_of_range, 1,
                                             time);
    structs_refuse<std::chrono::sys_seconds>(rfc["0(\"2013-03-21T20:04:00Z\")"], cbor::errc::incorrect_type,
                                             0, time);
    // The library keeps the tags 23, 24 and 32 for no type, so a user reads them as a cbor::tagged_item.
    const bytes one_to_four{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    CHECK(every_way_but_replace(cbor::tagged_item<bytes, 23>{one_to_four}) == rfc["23(h'01020304')"]);
    CHECK(every_way_but_replace(cbor::tagged_item<std::string, 32>{"http://www.example.com"}) ==
          rfc["32(\"http://www.example.com\")"]);
    CHECK(rfc["24(h'6449455446')"].size() == 8);

    CHECK(every_way_but_replace(bytes{}, one_to_four) == rfc["h''"]);
    CHECK(every_way_but_replace(one_to_four) == rfc["h'01020304'"]);
    CHECK(every_way(std::array<std::byte, 0>{}) == rfc["h''"]);
    CHECK(every_way(std::array{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}}) ==
          rfc["h'01020304'"]);
    CHECK(every_way_but_replace(std::span<const std::byte>{one_to_four}) == rfc["h'01020304'"]);
    CHECK(every_way_but_replace(std::string{}, std::string{"before"}) == rfc["\"\""]);
    CHECK(every_way_but_replace(std::string{"a"}) == rfc["\"a\""]);
    CHECK(every_way_but_replace(std::string_view{"IETF"}) == rfc["\"IETF\""]);
    CHECK(every_way_but_replace(std::string{"\"\\"}) == rfc["\"\\\"\\\\\""]);
    CHECK(every_way_but_replace(std::string{"ü"}) == rfc["\"\\u00fc\""]);
    CHECK(every_way_of_structs(u'水') == rfc["\"\\u6c34\""]);
    CHECK(every_way_of_structs(U'\U00010151') == rfc["\"\\ud800\\udd51\""]);

    using pair = std::pair<std::uint8_t, std::uint8_t>;
    using nested = std::tuple<std::uint8_t, pair, pair>;
    CHECK(every_way(std::tuple<>{}) == rfc["[]"]);
    CHECK(every_way_but_replace(std::vector<std::string>{}, {"before"}) == rfc["[]"]);
    CHECK(every_way(std::tuple<int, short, std::uint8_t>{1, short{2}, std::uint8_t{3}}) == rfc["[1, 2, 3]"]);
    CHECK(every_way(nested{1, {2, 3}, {4, 5}}) == rfc["[1, [2, 3], [4, 5]]"]);
    std::vector<std::uint8_t> one_to_25;
    for (std::uint8_t i = 1; i <= 25; ++i)
        one_to_25.push_back(i);
    structs_read(
        rfc["[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25]"],
        one_to_25);
    CHECK(every_way_but_replace(std::map<std::string, std::string>{}, {{"before", ""}}) == rfc["{}"]);
    CHECK(every_way_but_replace(std::map<std::uint8_t, std::uint8_t>{{1, 2}, {3, 4}}) == rfc["{1: 2, 3: 4}"]);
    CHECK(every_way_of_structs(a_number_and_a_list{1, {2, 3}}) == rfc["{\"a\": 1, \"b\": [2, 3]}"]);
    CHECK(every_way_of_structs(std::tuple<std::string, one_text>{"a", {"c"}}) ==
          rfc["[\"a\", {\"b\": \"c\"}]"]);
    CHECK(every_way_of_structs(five_texts{"E", "D", "C", "B", "A"}) ==
          rfc["{\"a\": \"A\", \"b\": \"B\", \"c\": \"C\", \"d\": \"D\", \"e\": \"E\"}"]);
    // A key that no member has is passed, and an item of another type has its place inside the map.
    structs_read(rfc["{\"a\": \"A\", \"b\": \"B\", \"c\": \"C\", \"d\": \"D\", \"e\": \"E\"}"],
                 one_text{"B"});
    structs_refuse<one_text>(rfc["{\"a\": 1, \"b\": [2, 3]}"], cbor::errc::incorrect_type, 6);

    // The examples that are left state no length at their head or inside. The library reads none of them, and
    // the error stands at the head that states no length.
    std::size_t refused = 0;
    for (std::size_t i = 0; i < rfc.examples.size(); ++i) {
        if (rfc.is_used[i])
            continue;
        ++refused;
        const example &row = rfc.examples[i];
        CAPTURE(row.diagnostic);
        const auto r = [&]() -> cbor::decode_result {
            if (row.diagnostic.starts_with("[1")) {
                nested value{};
                return decode(row.encoded, value);
            }
            if (row.diagnostic.starts_with("[\"a\"")) {
                std::tuple<std::string, one_text> value;
                return decode(row.encoded, value);
            }
            std::uint64_t value = 0;
            return decode(row.encoded, value);
        }();
        CHECK(r.ec == cbor::errc::indefinite_length);
        const bool stands_inside = !row.diagnostic.starts_with("(_") && !row.diagnostic.starts_with("[_") &&
                                   !row.diagnostic.starts_with("{_");
        CHECK((r.offset != 0) == stands_inside);
    }
    CHECK(refused == 11);
}
