#include "edn.hpp"

#include <map>

using cbor::errc;
using edn::bytes;
using edn::encoded;
using edn::is_refused;
using edn::is_written_as;

namespace
{

// The head of an array of one item, as often as the array is nested, around a number.
bytes nested_arrays(std::size_t depth)
{
    const bytes one_item = encoded(std::tuple<int>{1});
    bytes nested(depth, one_item.front());
    nested.push_back(one_item.back());
    return nested;
}

} // namespace

// Sections 2.4 to 2.6. Appendix A holds the simple forms; these are the ones that it does not hold.
TEST_CASE("containers stand inside each other in each order")
{
    using list = std::vector<std::string>;
    is_written_as(encoded(std::vector<list>{{}, {"a", "b"}, {}}), R"([[], ["a", "b"], []])");
    is_written_as(encoded(std::map<int, std::map<int, list>>{{1, {}}, {2, {{3, {}}, {4, {"c", "d"}}}}}),
                  R"({1: {}, 2: {3: [], 4: ["c", "d"]}})");
    // The library writes a list of numbers as a typed array (RFC 8746), and the notation shows what stands on
    // the wire.
    is_written_as(encoded(std::vector<std::uint8_t>{1, 2}), "64(h'0102')");
    is_written_as(encoded(std::map<bool, std::optional<int>>{{false, 1}, {true, std::nullopt}}),
                  "{false: 1, true: null}");
    is_written_as(encoded(cbor::tagged_item<std::map<int, std::string>, 1705>{{{1, "a"}}}),
                  R"(1705({1: "a"}))");
    is_written_as(encoded(std::tuple{cbor::simple_value{std::uint8_t{0}}, cbor::undefined,
                                     cbor::simple_value{std::uint8_t{32}}}),
                  "[simple(0), undefined, simple(32)]");
}

// The depth comes from outside, and the open containers stand in an array of a fixed size.
TEST_CASE("128 containers stand inside each other, and one more is refused at its head")
{
    const std::size_t greatest_depth = 128;
    is_written_as(nested_arrays(greatest_depth),
                  std::string(greatest_depth, '[') + "1" + std::string(greatest_depth, ']'));
    is_refused(nested_arrays(greatest_depth + 1), errc::nested_too_deep, greatest_depth);
    is_refused(ways::joined(ways::the_first(greatest_depth, nested_arrays(greatest_depth)),
                            encoded(cbor::tagged_item<int, 1705>{1})),
               errc::nested_too_deep, greatest_depth);
}

// A count states more items than there are bytes, and each cut of an item ends before the item does.
TEST_CASE("an item that is not whole is refused, and the text stays what it was")
{
    const bytes whole = encoded(std::tuple<std::vector<std::string>, double, std::map<int, bytes>>{
        {"abc", "d"}, 0.1, {{1, {std::byte{1}, std::byte{2}}}}});
    for (std::size_t size = 0; size < whole.size(); ++size)
        is_refused(ways::the_first(size, whole), errc::unexpected_end, size);
    const std::size_t size_of_a_long_head = 9;
    bytes greatest_count =
        ways::the_first(size_of_a_long_head, encoded(std::numeric_limits<std::uint64_t>::max()));
    const std::byte bits_of_a_map{0b101'00000};
    greatest_count.front() |= bits_of_a_map;
    is_refused(greatest_count, errc::unexpected_end, size_of_a_long_head);
}

// RFC 8949, section 3.3: a simple value below 32 has no form of two bytes.
TEST_CASE("a simple value in a form that is not well-formed is refused")
{
    bytes item = encoded(cbor::simple_value{std::uint8_t{255}});
    item.back() = std::byte{31};
    is_refused(item, errc::not_well_formed, 0);
}
