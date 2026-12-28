// The bench of the times of RFC 9581 in cbor::structs: a std::vector of std::chrono::sys_time of nanoseconds, each
// an item of tag 1001 with the whole seconds and a fraction of nanoseconds. As many times as fill COLD_BYTES.
// decode: cbor::structs::decode into a std::vector that keeps its memory. encode: cbor::structs::encode into a
// std::vector that keeps its memory.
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

namespace
{

using time_of_nanoseconds = std::chrono::sys_time<std::chrono::nanoseconds>;

std::vector<time_of_nanoseconds> the_times()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    const std::size_t bytes_of_one_time_on_the_wire = 17;
    const std::size_t count = static_cast<std::size_t>(std::stoull(std::string{given})) / bytes_of_one_time_on_the_wire;
    std::vector<time_of_nanoseconds> made;
    for (std::size_t i = 0; i < count; ++i)
        made.emplace_back(std::chrono::nanoseconds{1363896240000000000 + static_cast<std::int64_t>(i) * 1000000007 -
                                                   (i % 2 == 0 ? 0 : 2 * 1363896240000000000)});
    return made;
}

void decode(benchmark::State &state)
{
    const std::vector<time_of_nanoseconds> written = the_times();
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, written);
    std::vector<time_of_nanoseconds> value;
    for (auto _ : state) {
        auto r = cbor::structs::decode(bytes, value);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: the message was refused");
        benchmark::DoNotOptimize(value);
    }
    if (value != written)
        throw std::logic_error("bench: the times are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(bytes.size());
}

void encode(benchmark::State &state)
{
    const std::vector<time_of_nanoseconds> written = the_times();
    std::vector<std::byte> bytes;
    for (auto _ : state) {
        bytes.clear();
        cbor::structs::encode(bytes, written);
        benchmark::DoNotOptimize(bytes);
    }
}

BENCHMARK(decode)->Name("structs_decode_extended_times");
BENCHMARK(encode)->Name("structs_encode_extended_times");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
