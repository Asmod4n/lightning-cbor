// The bench of the types that take a map of six text keys with a uint32 each: a struct of the user and the
// maps of the standard library, which hold a key once by their nature.
// maps_decode_struct: a struct with six uint32 members; the read records each key in one bool.
// maps_decode_std_map, maps_decode_std_unordered_map, maps_decode_std_flat_map: the same bytes into a map
// from std::string_view to uint32, where try_emplace refuses a key that is there.
// Each iteration reads every message of a buffer of COLD_BYTES bytes into one value that is used again. A
// message is an array of 100 maps.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <flat_map>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace
{

struct record {
    std::uint32_t id;
    std::uint32_t count;
    std::uint32_t kind;
    std::uint32_t price;
    std::uint32_t weight;
    std::uint32_t height;
};

constexpr std::size_t records_of_a_message = 100;
constexpr std::uint32_t step_of_the_id = 7919;

std::size_t cold_bytes()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

struct input {
    std::vector<char> bytes;
    std::size_t messages = 0;
};

const input &the_input()
{
    static const input made = [] {
        std::vector<record> rows;
        for (std::uint32_t i = 0; i < records_of_a_message; ++i)
            rows.push_back({i * step_of_the_id, i, i + 1, i + 2, i + 3, i + 4});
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

template <class Row> void maps_decode(benchmark::State &state)
{
    const input &in = the_input();
    std::vector<Row> rows;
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

void maps_decode_struct(benchmark::State &state)
{
    maps_decode<record>(state);
}
void maps_decode_std_map(benchmark::State &state)
{
    maps_decode<std::map<std::string_view, std::uint32_t>>(state);
}
void maps_decode_std_unordered_map(benchmark::State &state)
{
    maps_decode<std::unordered_map<std::string_view, std::uint32_t>>(state);
}
void maps_decode_std_flat_map(benchmark::State &state)
{
    maps_decode<std::flat_map<std::string_view, std::uint32_t>>(state);
}

BENCHMARK(maps_decode_struct);
BENCHMARK(maps_decode_std_map);
BENCHMARK(maps_decode_std_unordered_map);
BENCHMARK(maps_decode_std_flat_map);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
