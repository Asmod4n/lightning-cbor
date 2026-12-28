// The input of a decoder comes from outside. This target gives libFuzzer every public read of cbor::structs:
// decode into a struct of most of the types that the library reads, decode into each of these types alone, a
// query at one path, at several paths and over a wildcard, and doc_end. Each read gets the input in a buffer of
// its exact size, so that AddressSanitizer sees a read past its end. A read that succeeds is written again, and
// the written bytes must be read again, because every item that the library reads it also writes.
#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace
{

enum class colour : std::uint8_t { red, green, blue };

struct inner {
    std::int64_t number;
    std::string text;
    std::optional<double> weight;
};

struct message {
    std::uint64_t id;
    std::int32_t small;
    bool flag;
    double real;
    float single;
    std::string name;
    std::vector<std::uint16_t> numbers;
    std::vector<inner> items;
    std::map<std::string, std::int64_t> table;
    std::optional<std::vector<std::byte>> blob;
    std::variant<std::int64_t, std::string, inner> choice;
    std::array<std::byte, 8> fixed;
    std::tuple<std::int32_t, std::string> pair;
    std::set<std::int32_t> set;
    std::deque<std::int8_t> deque;
    std::list<std::string> list;
    std::chrono::sys_seconds time;
    std::chrono::milliseconds duration;
    colour paint;
    cbor::tagged_item<std::string, 40000> tagged;
    cbor::simple_value simple;
};

struct viewed {
    std::uint64_t id;
    std::string_view name;
    std::span<const std::byte> bytes;
};

}
CBOR_DEFINE_TYPE(colour, 40001);
CBOR_DEFINE_TYPE(inner, 40002);
CBOR_DEFINE_TYPE(message, 40003);
CBOR_DEFINE_TYPE(viewed, 40004);
namespace
{

template <class T> void read_and_write_again(const std::vector<std::byte> &input)
{
    T value{};
    const cbor::decode_result read = cbor::structs::decode(input, value);
    if (!read)
        return;
    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    T again{};
    const cbor::decode_result read_again = cbor::structs::decode(written, again);
    if (!read_again)
        std::abort();
    std::vector<std::byte> written_again;
    cbor::structs::encode(written_again, again);
    if (written_again != written)
        std::abort();
}

template <class... Ts> void read_each(const std::vector<std::byte> &input)
{
    (read_and_write_again<Ts>(input), ...);
}

void read_what_is_not_written(const std::vector<std::byte> &input)
{
    cbor::owning<cbor::bignum> big;
    std::ignore = cbor::structs::decode(std::vector<std::byte>{input}, big);
    std::unordered_map<std::string, std::string> hashed;
    std::ignore = cbor::structs::decode(input, hashed);
    cbor::owning<viewed> owned;
    std::ignore = cbor::structs::decode(std::vector<std::byte>{input}, owned);
    if (std::move(owned).base() != input)
        std::abort();
}

void read_at_paths(const std::vector<std::byte> &input)
{
    std::string name;
    std::ignore = cbor::structs::at_path<"$.name">(input, name);
    std::int64_t number = 0;
    std::ignore = cbor::structs::at_path<"$.items[2].number">(input, number);
    std::ignore = cbor::structs::at_path<"$.items[-1].number">(input, number);
    std::ignore = cbor::structs::at_path<"$.items[{}].number">(input, number, std::int64_t{-3});
    cbor::owning<std::tuple<std::uint64_t, std::string_view>> id_and_name;
    std::ignore = cbor::structs::at_path<"$.id", "$.name">(std::vector<std::byte>{input}, id_and_name);
    std::size_t count = 0;
    std::ignore = cbor::structs::at_path<"$.numbers[*]">(input, [&](std::uint16_t) { ++count; });
    std::ignore = cbor::structs::at_path<"$.items[1:5:2]">(input, [&](const inner &) { ++count; });
    std::ignore = cbor::structs::at_path<"$.items[*]", "$.text">(input, [&](std::string_view) { ++count; });
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
// libFuzzer gives a pointer and a size, as a C interface does. This is the one place where they become a span.
#pragma clang unsafe_buffer_usage begin
    const std::span<const std::uint8_t> given{data, size};
#pragma clang unsafe_buffer_usage end
    std::vector<std::byte> input(size);
    std::ranges::transform(given, input.begin(), [](std::uint8_t b) { return std::byte{b}; });
    std::ignore = cbor::doc_end(input);
    read_each<message, inner, std::vector<inner>, std::map<std::int64_t, std::string>, std::string,
              std::vector<std::byte>, std::uint64_t, std::int64_t, double, std::chrono::sys_seconds,
              std::variant<std::uint64_t, std::string, std::vector<std::int8_t>>, std::optional<std::string>,
              std::array<std::uint32_t, 4>, cbor::undefined_t, colour>(input);
    read_what_is_not_written(input);
    read_at_paths(input);
    return 0;
}
