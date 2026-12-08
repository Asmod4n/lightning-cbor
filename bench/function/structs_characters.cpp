// The bench of cbor::structs for a std::vector of 1000 structs with four members of type char32_t. In each struct
// the four members take one, two, three and four octets of UTF-8, so every length of RFC 3629 is written and read.
// decode reads every message of a buffer of COLD_BYTES bytes into one value that is used again; encode writes
// as many messages into one std::vector that keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace structs_characters
{

struct record {
    char32_t of_one_octet;
    char32_t of_two_octets;
    char32_t of_three_octets;
    char32_t of_four_octets;
    bool operator==(const record &) const = default;
};

}

namespace
{
using structs_characters::record;

constexpr std::size_t count_of_records = 1000;
// The first character of each length, by the table of RFC 3629, section 3.
constexpr char32_t first_of_one_octet = U' ';
constexpr char32_t first_of_two_octets = U'\u0080';
constexpr char32_t first_of_three_octets = U'ࠀ';
constexpr char32_t first_of_four_octets = U'\U00010000';
// The records differ, so that no compiler writes one constant message.
constexpr char32_t count_of_different_characters = 64;

std::vector<record> the_records()
{
    std::vector<record> made;
    for (char32_t i = 0; i < count_of_records; ++i) {
        const char32_t step = i % count_of_different_characters;
        made.push_back(record{first_of_one_octet + step, first_of_two_octets + step, first_of_three_octets + step,
                              first_of_four_octets + step});
    }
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
    if (read != value)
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

BENCHMARK(decode)->Name("structs_decode_records_of_characters");
BENCHMARK(encode)->Name("structs_encode_records_of_characters");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
