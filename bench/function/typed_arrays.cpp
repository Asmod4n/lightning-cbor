// The bench of a std::vector<float> of 1000 elements in cbor::schema, for the change from a plain array (one
// CBOR item for each element) to a typed array of RFC 8746 (one byte string). Commit a writes the plain array
// and commit b the typed array; each binary reads what its own commit wrote. Each row handles as many copies
// of the message as fill COLD_BYTES with the floats themselves, each copy in a block of its own.
// decode: cbor::schema::decode, which checks each head. unverified_decode: only the bounds.
// one_element: cbor::schema::at_path of $.values[500]. encode: cbor::schema::encode into a std::vector that
// keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace typed_arrays
{

struct record {
    std::vector<float> values;
};

}
CBOR_DEFINE_TYPE_MEMBERS(typed_arrays::record, 2001);

namespace
{

using typed_arrays::record;

constexpr std::size_t count_of_elements = 1000;

record the_record()
{
    record made;
    for (std::size_t i = 0; i < count_of_elements; ++i)
        made.values.push_back(static_cast<float>(i) * 1.5F);
    return made;
}

std::size_t copies()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / (count_of_elements * sizeof(float));
}

std::vector<std::vector<std::byte>> the_messages()
{
    std::vector<std::byte> message;
    cbor::schema::encode(message, the_record());
    return std::vector<std::vector<std::byte>>(copies(), message);
}

template <class Read> void read_each_copy(benchmark::State &state, Read read)
{
    const std::vector<std::vector<std::byte>> all = the_messages();
    record value{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            if (!read(std::span<const std::byte>{copy}, value)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(value);
        }
    }
    if (value.values != the_record().values)
        throw std::logic_error("bench: the values are not the ones that were written");
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(all.front().size());
}

void decode(benchmark::State &state)
{
    read_each_copy(state, [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::decode(from, to);
        return static_cast<bool>(r);
    });
}
void unverified_decode(benchmark::State &state)
{
    read_each_copy(state, [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(r);
    });
}
void one_element(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages();
    for (auto _ : state) {
        float sum = 0;
        for (const std::vector<std::byte> &copy : all) {
            float value = 0;
            auto r = cbor::schema::at_path<record, "$.values[500]">(copy, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            sum += value;
        }
        benchmark::DoNotOptimize(sum);
    }
}
void encode(benchmark::State &state)
{
    const record value = the_record();
    const std::size_t count = copies();
    std::vector<std::byte> message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
}

BENCHMARK(decode);
BENCHMARK(unverified_decode);
BENCHMARK(one_element);
BENCHMARK(encode);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
