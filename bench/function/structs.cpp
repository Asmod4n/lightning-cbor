// The bench of cbor::structs for an array of structs: each struct is a map of six text keys with a uint32, a
// text of 21 bytes, a double, a bool, a uint32 and a uint16.
// structs_decode_records_string: cbor::structs::decode into a std::vector of structs with a std::string.
// structs_decode_records_view: the same with a std::string_view.
// glaze_decode_records_string: glz::read_cbor of Glaze v9.1.0 into the same std::vector, as the other library
// that reads a struct from CBOR with no tree. Glaze makes no check for a repeated or a missing key.
// structs_decode_tagged_records_string and _view: the same records, each behind the tag 4001. A macro of the
// build chooses the destination: with no macro a std::vector of the struct that names that tag;
// ARM_VARIANT_OF_TWO a std::vector of a std::variant with one other alternative before the struct;
// ARM_VARIANT_OF_EIGHT with seven other alternatives before it, so the struct is the last that is compared.
// structs_decode_times: one array of 400000 std::chrono::sys_seconds (tag 1), read into one std::vector.
// Each iteration reads every message of a buffer of COLD_BYTES bytes into one value that is used again.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>
#if __has_include(<cbor/chrono.hpp>)
#include <cbor/chrono.hpp>
#endif
#include <glaze/cbor.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Glaze reads the names of the members through a variable that clang does not let a type of an unnamed
// namespace use, so the struct stands in a namespace with a name.
namespace bench_of_structs
{

template <class Text> struct record {
    std::uint32_t id;
    Text name;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
};

template <class Text> struct tagged_record {
    std::uint32_t id;
    Text name;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
};
// An alternative that no message of the bench holds.
template <std::uint64_t Number> struct other {
    std::uint32_t id;
};

}
template <class Text> struct cbor::describe_members<bench_of_structs::tagged_record<Text>> {
    static constexpr std::uint64_t tag{4001};
};
template <std::uint64_t Number> struct cbor::describe_members<bench_of_structs::other<Number>> {
    static constexpr std::uint64_t tag{Number};
};

namespace
{

using bench_of_structs::other;
using bench_of_structs::record;
using bench_of_structs::tagged_record;

#if defined(ARM_VARIANT_OF_EIGHT)
template <class Text>
using destination_of_a_tagged_record = std::variant<other<4002>, other<4003>, other<4004>, other<4005>, other<4006>,
                                                    other<4007>, other<4008>, tagged_record<Text>>;
#elif defined(ARM_VARIANT_OF_TWO)
template <class Text> using destination_of_a_tagged_record = std::variant<other<4002>, tagged_record<Text>>;
#else
template <class Text> using destination_of_a_tagged_record = tagged_record<Text>;
#endif

constexpr std::size_t records_of_a_message = 100;
constexpr std::uint32_t step_of_the_id = 7919;
constexpr std::uint16_t kinds = 9;

std::size_t cold_bytes()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

// One buffer for the whole run, made once: the same message again and again until the buffer is COLD_BYTES long.
struct input {
    std::vector<char> bytes;
    std::size_t messages = 0;
};

// A third of the prices keeps every bit of a double, a third fits a float of 32 bits, and a third fits a float
// of 16 bits, so that a writer of the shortest float takes each of its paths.
constexpr double price_that_needs_a_double = 0.1;
constexpr double price_that_fits_a_single = 1000000.5;
constexpr double price_that_fits_a_half = 1.5;
constexpr std::size_t kinds_of_prices = 3;
double price_of_record(std::size_t i)
{
    const std::array<double, kinds_of_prices> prices{price_that_needs_a_double, price_that_fits_a_single,
                                                     price_that_fits_a_half};
    return prices[i % kinds_of_prices] + static_cast<double>(i);
}

const std::vector<record<std::string_view>> &the_rows()
{
    static const std::vector<record<std::string_view>> made = [] {
        std::vector<record<std::string_view>> rows;
        for (std::size_t i = 0; i < records_of_a_message; ++i)
            rows.push_back({static_cast<std::uint32_t>(i) * step_of_the_id, "a name of some length",
                            price_of_record(i), i % 2 == 0, static_cast<std::uint32_t>(i),
                            static_cast<std::uint16_t>(i % kinds)});
        return rows;
    }();
    return made;
}

const input &the_input()
{
    static const input made = [] {
        const std::vector<record<std::string_view>> &rows = the_rows();
        input in;
        const std::size_t wanted = cold_bytes();
        while (in.bytes.size() < wanted) {
            cbor::structs::encode(in.bytes, rows);
            ++in.messages;
        }
        return in;
    }();
    return made;
}

template <class Text> void structs_decode_records(benchmark::State &state)
{
    const input &in = the_input();
    std::vector<record<Text>> rows;
    for (auto _ : state) {
        std::span<const char> rest{in.bytes};
        for (std::size_t message = 0; message < in.messages; ++message) {
            auto r = cbor::structs::decode(rest, rows);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a message did not decode");
            benchmark::DoNotOptimize(rows.data());
            rest = rest.subspan(r.offset);
        }
    }
    state.SetItemsProcessed(state.iterations() *
                            static_cast<benchmark::IterationCount>(in.messages * records_of_a_message));
}

const input &the_tagged_input()
{
    static const input made = [] {
        std::vector<tagged_record<std::string_view>> rows;
        for (std::size_t i = 0; i < records_of_a_message; ++i)
            rows.push_back({static_cast<std::uint32_t>(i) * step_of_the_id, "a name of some length",
                            1.5 + static_cast<double>(i), i % 2 == 0, static_cast<std::uint32_t>(i),
                            static_cast<std::uint16_t>(i % kinds)});
        input in;
        const std::size_t wanted = cold_bytes();
        while (in.bytes.size() < wanted) {
            cbor::structs::encode(in.bytes, rows);
            ++in.messages;
        }
        return in;
    }();
    return made;
}

template <class Text> void structs_decode_tagged_records(benchmark::State &state)
{
    const input &in = the_tagged_input();
    std::vector<destination_of_a_tagged_record<Text>> rows;
    for (auto _ : state) {
        std::span<const char> rest{in.bytes};
        for (std::size_t message = 0; message < in.messages; ++message) {
            auto r = cbor::structs::decode(rest, rows);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a message did not decode");
            benchmark::DoNotOptimize(rows.data());
            rest = rest.subspan(r.offset);
        }
    }
    state.SetItemsProcessed(state.iterations() *
                            static_cast<benchmark::IterationCount>(in.messages * records_of_a_message));
}
void structs_decode_tagged_records_string(benchmark::State &state)
{
    structs_decode_tagged_records<std::string>(state);
}
void structs_decode_tagged_records_view(benchmark::State &state)
{
    structs_decode_tagged_records<std::string_view>(state);
}

void structs_decode_records_string(benchmark::State &state)
{
    structs_decode_records<std::string>(state);
}
void structs_decode_records_view(benchmark::State &state)
{
    structs_decode_records<std::string_view>(state);
}

void glaze_decode_records_string(benchmark::State &state)
{
    const input &in = the_input();
    // Glaze reads one message from the start of a buffer and does not say where it ended, so this row reads
    // the first message again for each message of the buffer.
    std::vector<char> first;
    {
        std::vector<record<std::string>> rows;
        auto r = cbor::structs::decode(in.bytes, rows);
        if (!r)
            throw std::logic_error("bench: the first message did not decode");
        first.assign(in.bytes.begin(), in.bytes.begin() + static_cast<std::ptrdiff_t>(r.offset));
    }
    std::vector<record<std::string>> rows;
    for (auto _ : state) {
        for (std::size_t message = 0; message < in.messages; ++message) {
            if (glz::read_cbor(rows, std::string_view{first.data(), first.size()})) [[unlikely]]
                throw std::logic_error("bench: Glaze did not decode a message");
            benchmark::DoNotOptimize(rows.data());
        }
    }
    state.SetItemsProcessed(state.iterations() *
                            static_cast<benchmark::IterationCount>(in.messages * records_of_a_message));
}

// structs_encode_records: cbor::structs::encode of the message of the decode rows, as many times as the buffer
// of the decode rows holds messages, into one std::vector that keeps its memory.
void structs_encode_records(benchmark::State &state)
{
    const std::vector<record<std::string_view>> &rows = the_rows();
    const std::size_t messages = the_input().messages;
    std::vector<char> bytes;
    bytes.reserve(the_input().bytes.size());
    for (auto _ : state) {
        bytes.clear();
        for (std::size_t i = 0; i < messages; ++i)
            cbor::structs::encode(bytes, rows);
        benchmark::DoNotOptimize(bytes.data());
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(messages * records_of_a_message));
}
// structs_decode_times: cbor::structs::decode of one array of std::chrono::sys_seconds, each tag 1 before an
// integer of four bytes, into one std::vector that is used again.
void structs_decode_times(benchmark::State &state)
{
    static const std::vector<char> bytes = [] {
        const std::size_t count_of_times = 400000;
        const std::int64_t first_second = 1700000000;
        const std::int64_t seconds_between_two = 977;
        std::vector<std::chrono::sys_seconds> times;
        for (std::size_t made = 0; made < count_of_times; ++made)
            times.push_back(std::chrono::sys_seconds{
                std::chrono::seconds{first_second + static_cast<std::int64_t>(made) * seconds_between_two}});
        std::vector<char> encoded;
        cbor::structs::encode(encoded, times);
        return encoded;
    }();
    std::vector<std::chrono::sys_seconds> times;
    for (auto _ : state) {
        auto read = cbor::structs::decode(bytes, times);
        if (!read)
            throw std::runtime_error{"structs_decode_times: the decode failed"};
        benchmark::DoNotOptimize(times.data());
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(times.size()));
}
BENCHMARK(structs_decode_times);
BENCHMARK(structs_encode_records);
BENCHMARK(structs_decode_records_string);
BENCHMARK(structs_decode_records_view);
BENCHMARK(glaze_decode_records_string);
BENCHMARK(structs_decode_tagged_records_string);
BENCHMARK(structs_decode_tagged_records_view);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
