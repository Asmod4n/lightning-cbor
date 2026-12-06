// The bench of a value that the compiler knows, in cbor::structs: a struct with a text of 11 characters and a
// number, 24 bytes on the wire. encode: cbor::structs::encode of the value, as many times as fill COLD_BYTES, into
// a std::vector that keeps its memory. copy_of_the_encoded: the std::array that the compiler made with
// cbor::structs::encode<value>(), appended to the same std::vector as many times.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace structs_known
{

struct record {
    std::string_view body;
    std::uint16_t info;
};
inline constexpr record value{"hello world", 16};

}

namespace
{

std::size_t count_of_items()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / cbor::structs::encode<structs_known::value>().size();
}

void encode(benchmark::State &state)
{
    const std::size_t count = count_of_items();
    std::vector<std::byte> bytes;
    for (auto _ : state) {
        bytes.clear();
        for (std::size_t i = 0; i < count; ++i)
            cbor::structs::encode(bytes, structs_known::value);
        benchmark::DoNotOptimize(bytes);
    }
}

void copy_of_the_encoded(benchmark::State &state)
{
    const std::size_t count = count_of_items();
    std::vector<std::byte> bytes;
    for (auto _ : state) {
        bytes.clear();
        for (std::size_t i = 0; i < count; ++i)
            bytes.append_range(cbor::structs::encode<structs_known::value>());
        benchmark::DoNotOptimize(bytes);
    }
}

BENCHMARK(encode)->Name("structs_encode_a_known_value");
BENCHMARK(copy_of_the_encoded)->Name("structs_copy_of_the_encoded");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
