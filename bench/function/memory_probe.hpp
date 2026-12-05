// The memory probe of a function bench: one read pass over COLD_BYTES bytes that no library touches. It runs as
// the first and as the last row of a bench process, and bench/pairs.py reads from the two times whether the
// process ran at one speed of the machine.
#ifndef CBOR_BENCH_MEMORY_PROBE_HPP
#define CBOR_BENCH_MEMORY_PROBE_HPP

#include <benchmark/benchmark.h>

#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

void memory_probe(benchmark::State &state)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    const std::vector<std::uint64_t> words(std::stoull(std::string{given}) / sizeof(std::uint64_t), 1);
    for (auto _ : state) {
        std::uint64_t sum = std::reduce(words.begin(), words.end(), std::uint64_t{0});
        benchmark::DoNotOptimize(sum);
    }
}
BENCHMARK(memory_probe)->Name("memory_probe_before");

}

#endif
