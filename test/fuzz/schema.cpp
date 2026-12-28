// The input of a decoder comes from outside, and the unverified reads trust the types but not the bounds.
// This target gives libFuzzer every public read of cbor::schema: decode and unverified_decode of a struct of
// fixed size and of a struct with dynamic members, at_path and unverified_at_path of one item and of a
// wildcard, and replace_at_path into a copy of the input. A verified read that succeeds is written again, and
// the written bytes must be read again.
#include <cbor/schema.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

struct wheel {
    std::uint16_t diameter;
    std::int8_t pressure;
};

struct fixed {
    std::uint32_t id;
    std::int64_t big;
    double real;
    bool flag;
    std::array<std::uint16_t, 4> numbers;
    std::array<std::byte, 16> key;
    wheel front;
    std::optional<std::int32_t> maybe;
};

struct car {
    std::string make;
    std::uint8_t seats;
    std::vector<wheel> wheels;
    std::vector<std::uint32_t> parts;
    std::vector<std::string> notes;
    std::optional<std::string> owner;
    std::variant<wheel, fixed> spare;
    std::deque<std::int16_t> marks;
    std::tuple<std::uint8_t, std::string> label;
};

struct viewed {
    std::uint32_t id;
    std::string_view name;
    std::span<const std::byte> bytes;
};

} // namespace
CBOR_DEFINE_TYPE(wheel, 41001);
CBOR_DEFINE_TYPE(fixed, 41002);
CBOR_DEFINE_TYPE(car, 41003);
CBOR_DEFINE_TYPE(viewed, 41004);
namespace
{

template <class T> void read_and_write_again(const std::vector<std::byte> &input)
{
    T value{};
    const cbor::decode_result read = cbor::schema::decode(input, value);
    T trusted{};
    std::ignore = cbor::schema::unverified_decode(input, trusted);
    if (!read)
        return;
    std::vector<std::byte> written;
    cbor::schema::encode(written, value);
    T again{};
    const cbor::decode_result read_again = cbor::schema::decode(written, again);
    if (!read_again)
        std::abort();
    std::vector<std::byte> written_again;
    cbor::schema::encode(written_again, again);
    if (written_again != written)
        std::abort();
}

void read_the_views(const std::vector<std::byte> &input)
{
    cbor::owning<viewed> value;
    std::ignore = cbor::schema::decode(std::vector<std::byte>{input}, value);
    cbor::owning<viewed> trusted;
    std::ignore = cbor::schema::unverified_decode(std::vector<std::byte>{input}, trusted);
}

// The unverified read of a view trusts nothing but its own compare of each length, so every member is read. A
// message that decode accepts gives no error in a read.
void read_each_member_in_place(const std::vector<std::byte> &input)
{
    const auto read_all = [](cbor::schema::view<car> &value) {
        std::size_t sum = value.get<&car::make>().size() + value.get<&car::seats>();
        for (const wheel &one : value.get<&car::wheels>())
            sum += one.diameter;
        for (const std::uint32_t one : value.get<&car::parts>())
            sum += one;
        for (const std::string_view one : value.get<&car::notes>())
            sum += one.empty() ? 0 : static_cast<unsigned char>(one.back());
        sum += value.get<&car::owner>().value_or("").size() + value.get<&car::spare>().index();
        for (const std::int16_t one : value.get<&car::marks>())
            sum += one < 0 ? 1U : 0U;
        return sum + std::get<1>(value.get<&car::label>()).size();
    };
    cbor::owning<cbor::schema::view<car>> value;
    const cbor::decode_result r = cbor::schema::decode(std::vector<std::byte>{input}, value);
    std::ignore = read_all(*value);
    if (r && !*value)
        std::abort();
    std::ignore = cbor::schema::unverified_decode(std::vector<std::byte>{input}, value);
    std::ignore = read_all(*value);
}

void read_at_paths(const std::vector<std::byte> &input)
{
    std::uint16_t number = 0;
    std::ignore = cbor::schema::at_path<"$.numbers[2]", fixed>(input, number);
    std::ignore = cbor::schema::unverified_at_path<"$.numbers[2]", fixed>(input, number);
    std::string make;
    std::ignore = cbor::schema::at_path<"$.make", car>(input, make);
    std::ignore = cbor::schema::unverified_at_path<"$.make", car>(input, make);
    std::uint16_t diameter = 0;
    std::ignore = cbor::schema::at_path<"$.wheels[1].diameter", car>(input, diameter);
    std::ignore = cbor::schema::unverified_at_path<"$.wheels[-1].diameter", car>(input, diameter);
    std::uint32_t part = 0;
    std::ignore = cbor::schema::at_path<"$.parts[{}]", car>(input, part, std::int64_t{3});
    std::ignore = cbor::schema::unverified_at_path<"$.parts[{}]", car>(input, part, std::int64_t{-2});
    std::size_t count = 0;
    std::ignore = cbor::schema::at_path<"$.notes[*]", car>(input, [&](std::string_view) { ++count; });
    std::ignore =
        cbor::schema::unverified_at_path<"$.wheels[*]", car>(input, [&](const wheel &) { ++count; });
}

void replace_at_paths(const std::vector<std::byte> &input)
{
    std::vector<std::byte> copy = input;
    std::ignore = cbor::schema::replace_at_path<"$.id", fixed>(copy, std::uint32_t{7});
    std::ignore = cbor::schema::replace_at_path<"$.front", fixed>(copy, wheel{1, 2});
    std::ignore = cbor::schema::replace_at_path<"$.seats", car>(copy, std::uint8_t{4});
    std::ignore = cbor::schema::replace_at_path<"$.real", fixed>(std::span<std::byte>{copy}, 2.5);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
// libFuzzer gives a pointer and a size, as a C interface does. This is the one place where they become a
// span.
#pragma clang unsafe_buffer_usage begin
    const std::span<const std::uint8_t> given{data, size};
#pragma clang unsafe_buffer_usage end
    std::vector<std::byte> input(size);
    std::ranges::transform(given, input.begin(), [](std::uint8_t b) { return std::byte{b}; });
    read_and_write_again<fixed>(input);
    read_and_write_again<car>(input);
    read_and_write_again<wheel>(input);
    read_the_views(input);
    read_each_member_in_place(input);
    read_at_paths(input);
    replace_at_paths(input);
    return 0;
}
