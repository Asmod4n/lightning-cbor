// The bench of the times of RFC 9581 in cbor::schema: a struct with a std::vector of std::chrono::sys_time of
// nanoseconds, each an item of 20 bytes (tag 1001, the whole seconds in 8 bytes, the fraction in 4 bytes). As many
// times as fill COLD_BYTES. decode checks each head and the range; unverified_decode checks the bounds only;
// encode writes into a std::vector that keeps its memory. structs_decode reads the same bytes with
// cbor::structs, which takes each head as it comes.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace schema_times
{

using time_of_nanoseconds = std::chrono::sys_time<std::chrono::nanoseconds>;
struct record {
    static constexpr cbor::tag tag{2001};
    std::vector<time_of_nanoseconds> times;
};

}

namespace
{

using schema_times::record, schema_times::time_of_nanoseconds;

record the_record()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    const std::size_t bytes_of_one_time_on_the_wire = 20;
    const std::size_t count = static_cast<std::size_t>(std::stoull(std::string{given})) / bytes_of_one_time_on_the_wire;
    record made;
    for (std::size_t i = 0; i < count; ++i)
        made.times.emplace_back(std::chrono::nanoseconds{1363896240000000000 + static_cast<std::int64_t>(i) * 1000000007 -
                                                         (i % 2 == 0 ? 0 : 2 * 1363896240000000000)});
    return made;
}

template <class Read> void read_the_message(benchmark::State &state, Read read)
{
    const record written = the_record();
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, written);
    record value{};
    for (auto _ : state) {
        if (!read(bytes, value)) [[unlikely]]
            throw std::logic_error("bench: the message was refused");
        benchmark::DoNotOptimize(value);
    }
    if (value.times != written.times)
        throw std::logic_error("bench: the times are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(bytes.size());
}

void decode(benchmark::State &state)
{
    read_the_message(state, [](const std::vector<std::byte> &from, record &to) {
        auto r = cbor::schema::decode(from, to);
        return static_cast<bool>(r);
    });
}
void unverified_decode(benchmark::State &state)
{
    read_the_message(state, [](const std::vector<std::byte> &from, record &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(r);
    });
}
void structs_decode(benchmark::State &state)
{
    const record written = the_record();
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, written);
    cbor::tagged_item<2001, std::vector<std::vector<time_of_nanoseconds>>> value{};
    for (auto _ : state) {
        auto r = cbor::structs::decode(bytes, value);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: the message was refused");
        benchmark::DoNotOptimize(value);
    }
}
void encode(benchmark::State &state)
{
    const record written = the_record();
    std::vector<std::byte> bytes;
    for (auto _ : state) {
        bytes.clear();
        cbor::schema::encode(bytes, written);
        benchmark::DoNotOptimize(bytes);
    }
}

BENCHMARK(decode)->Name("schema_decode_times");
BENCHMARK(unverified_decode)->Name("schema_unverified_decode_times");
BENCHMARK(structs_decode)->Name("structs_decode_the_times_of_schema");
BENCHMARK(encode)->Name("schema_encode_times");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
