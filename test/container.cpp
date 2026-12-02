#include "appendix_a.hpp"

#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

// The compiler runs the read of a nested value and every cut of its bytes: no cut reads outside the bytes.
constexpr bool a_nested_value_comes_back_and_every_cut_fails()
{
    const std::vector<std::vector<std::string>> value{{"a", "cc"}, {}, {"a text of some length"}};
    std::vector<char> encoded;
    cbor::structs::encode(encoded, value);
    std::vector<std::vector<std::string>> decoded;
    auto r = cbor::structs::decode(encoded, decoded);
    if (!r || decoded != value || r.offset != encoded.size())
        return false;
    for (std::size_t kept = 0; kept < encoded.size(); ++kept) {
        std::vector<std::vector<std::string>> cut = value;
        auto failed = cbor::structs::decode(std::span{encoded}.first(kept), cut);
        if (failed || failed.ec != cbor::errc::unexpected_end || failed.offset != kept || !cut.empty())
            return false;
    }
    return true;
}
static_assert(a_nested_value_comes_back_and_every_cut_fails());

}

// RFC 8949 Appendix A holds two maps whose keys and values are all texts. They are the examples that a
// std::map of one key type and one value type reads; the other maps and the arrays of the appendix mix types
// or hold numbers, and they wait for the types that read them.
TEST_CASE("decode reads the maps of texts of RFC 8949 Appendix A")
{
    std::size_t rows = 0;
    for (const example &row : examples_of_appendix_a()) {
        const std::string &d = row.diagnostic;
        const bool is_the_map_of_five = d.starts_with("{\"a\": \"A\"");
        if (d != "{}" && !is_the_map_of_five)
            continue;
        ++rows;
        CAPTURE(d);
        std::map<std::string_view, std::string_view> value;
        auto r = cbor::structs::decode(row.encoded, value);
        CHECK(r);
        CHECK(r.offset == row.encoded.size());
        std::string walked = "{";
        for (const auto &[key, mapped] : value)
            ((((walked += '"') += key) += "\": \"") += mapped) += "\", ";
        if (!value.empty())
            walked.resize(walked.size() - 2);
        walked += '}';
        CHECK(walked == d);

        std::vector<std::byte> written;
        cbor::structs::encode(written, value);
        CHECK(written == row.encoded);
    }
    CHECK(rows == 2);
}

// A map of the wire may hold a key twice. A std::map cannot, and the declaration says that this is an error
// and not a silent choice of one of the two values.
TEST_CASE("a key that comes twice is an error at the place of the second key")
{
    std::vector<std::byte> one_pair;
    cbor::structs::encode(one_pair, std::map<std::string, bool>{{"a", true}});
    std::vector<std::byte> same_pair_twice;
    cbor::structs::encode(same_pair_twice, std::map<std::string, bool>{{"a", true}, {"b", true}});
    // The second pair is replaced by a copy of the first, so the head still says two pairs.
    const std::size_t size_of_the_head = 1;
    const std::size_t size_of_a_pair = one_pair.size() - size_of_the_head;
    std::ranges::copy(std::span{one_pair}.subspan(size_of_the_head),
                      same_pair_twice.begin() + static_cast<std::ptrdiff_t>(size_of_the_head + size_of_a_pair));

    std::map<std::string, bool> value{{"set before the call", false}};
    auto r = cbor::structs::decode(same_pair_twice, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::duplicate_key);
    CHECK(r.offset == size_of_the_head + size_of_a_pair);
    CHECK(value.empty());
}

// The result names the place of an error inside a nested value, so that a user finds it in the bytes.
TEST_CASE("an error inside a nested value is reported at its own place")
{
    std::vector<std::byte> encoded;
    cbor::structs::encode(encoded, std::vector<std::vector<std::string>>{{"a", "b"}, {"c"}});
    std::vector<std::byte> number;
    cbor::structs::encode(number, std::uint8_t{200});
    // The text "c" is replaced by an integer of the same size: one head and one byte.
    std::ranges::copy(number, encoded.end() - static_cast<std::ptrdiff_t>(number.size()));

    std::vector<std::vector<std::string>> value;
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == encoded.size() - number.size());
    CHECK(value.empty());
}
