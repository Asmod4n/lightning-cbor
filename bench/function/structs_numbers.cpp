// The bench of the encode of structs of numbers in cbor::structs. numbers: four integers (two unsigned, one
// negative, one of one byte), 26 bytes on the wire. readings: two unsigned integers, a negative integer, a double
// and a time of RFC 9581, 60 bytes on the wire. Each row encodes a std::vector of as many structs as fill
// COLD_BYTES into a std::vector that keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>
#if __has_include(<cbor/chrono.hpp>)
#include <cbor/chrono.hpp>
#endif

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace structs_numbers
{

struct numbers {
    std::uint32_t a;
    std::uint16_t b;
    std::int64_t c;
    std::uint8_t d;
};
struct reading {
    std::uint32_t id;
    std::uint16_t kind;
    std::int64_t delta;
    double price;
    std::chrono::sys_time<std::chrono::nanoseconds> at;
};

}

namespace
{

using structs_numbers::numbers, structs_numbers::reading;

std::size_t count_for(std::size_t bytes_of_one_on_the_wire)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / bytes_of_one_on_the_wire;
}

numbers made(std::size_t i, numbers)
{
    return {static_cast<std::uint32_t>(i * 2654435761U), static_cast<std::uint16_t>(i), -static_cast<std::int64_t>(i) * 70001,
            static_cast<std::uint8_t>(i)};
}
reading made(std::size_t i, reading)
{
    const std::int64_t far = 1363896240000000000 + static_cast<std::int64_t>(i) * 1000000007;
    return {static_cast<std::uint32_t>(i * 2654435761U), static_cast<std::uint16_t>(i), -static_cast<std::int64_t>(i) * 70001,
            static_cast<double>(i) * 0.25, std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::nanoseconds{i % 2 == 0 ? far : -far}}};
}

template <class T, std::size_t bytes_of_one_on_the_wire> void encode(benchmark::State &state)
{
    std::vector<T> values;
    const std::size_t count = count_for(bytes_of_one_on_the_wire);
    for (std::size_t i = 0; i < count; ++i)
        values.push_back(made(i, T{}));
    std::vector<std::byte> bytes;
    for (auto _ : state) {
        bytes.clear();
        cbor::structs::encode(bytes, values);
        benchmark::DoNotOptimize(bytes);
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(bytes.size());
}

BENCHMARK(encode<numbers, 26>)->Name("structs_encode_numbers");
BENCHMARK(encode<reading, 60>)->Name("structs_encode_readings");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
