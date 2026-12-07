// The bench of cbor::structs for a std::vector of 1000 structs with members that are a std::optional: an id, a
// name as a text view that is present in every second struct, a count that is present in every third, and a flag.
// decode reads every message of a buffer of COLD_BYTES bytes into one value that is used again; encode writes
// as many messages into one std::vector that keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace structs_optional_members
{

struct record {
    std::uint32_t id;
    std::optional<std::string_view> name;
    std::optional<std::uint32_t> count;
    bool ok;
    bool operator==(const record &) const = default;
};

}

namespace
{
using structs_optional_members::record;

constexpr std::size_t count_of_records = 1000;

std::vector<record> the_records()
{
    std::vector<record> made;
    for (std::uint32_t i = 0; i < count_of_records; ++i)
        made.push_back(record{i, i % 2 == 0 ? std::optional<std::string_view>{"a name of 21 letters."} : std::nullopt,
                              i % 3 == 0 ? std::optional<std::uint32_t>{i * 7} : std::nullopt, i % 5 == 0});
    return made;
}

std::size_t count_of_messages_in_the_cold_bytes(std::size_t size_of_a_message)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / size_of_a_message;
}

void decode(benchmark::State &state)
{
    const std::vector<record> value = the_records();
    std::vector<std::byte> message;
    cbor::structs::encode(message, value);
    const std::vector<std::vector<std::byte>> all(count_of_messages_in_the_cold_bytes(message.size()), message);
    std::vector<record> read;
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            const auto result = cbor::structs::decode(copy, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (read.size() != value.size() || read.back().id != value.back().id || read.front().name != value.front().name)
        throw std::logic_error("bench: the values are not the ones that were written");
}

void encode(benchmark::State &state)
{
    const std::vector<record> value = the_records();
    std::vector<std::byte> message;
    cbor::structs::encode(message, value);
    const std::size_t count = count_of_messages_in_the_cold_bytes(message.size());
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::structs::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
}

BENCHMARK(decode)->Name("structs_decode_records_with_optional_members");
BENCHMARK(encode)->Name("structs_encode_records_with_optional_members");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
