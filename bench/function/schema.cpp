// The bench of cbor::schema against cbor::structs for the same records: uint32 id, double price, bool ok,
// uint32 count, uint16 kind, int64 stamp.
// schema_decode: cbor::schema::decode, which checks the head of each member and the range of each signed number.
// schema_unverified_decode: cbor::schema::unverified_decode, which checks only that the record lies inside the input.
// structs_decode: cbor::structs::decode of the same record as a map of six text keys, which checks every head,
//   finds each member by its name and refuses a repeated and a missing key.
// Each iteration reads every record of a buffer of COLD_BYTES bytes, one after the other, into one value.
#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

struct record {
    static constexpr cbor::tag tag{2001};
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
};

constexpr std::uint32_t step_of_the_id = 7919;
constexpr std::uint16_t kinds = 9;

record the_record(std::uint32_t i)
{
    return {i * step_of_the_id, 1.5 + i, i % 2 == 0, i, static_cast<std::uint16_t>(i % kinds), -std::int64_t{i}};
}

std::size_t cold_bytes()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

struct input {
    static constexpr cbor::tag tag{2002};
    std::vector<std::byte> bytes;
    std::size_t records = 0;
};

template <class Encode> input fill(Encode encode)
{
    input in;
    const std::size_t wanted = cold_bytes();
    while (in.bytes.size() < wanted)
        encode(in.bytes, the_record(static_cast<std::uint32_t>(in.records++)));
    return in;
}

template <class Decode> void read_each_record(benchmark::State &state, const input &in, Decode decode)
{
    record value{};
    for (auto _ : state) {
        std::span<const std::byte> rest{in.bytes};
        for (std::size_t i = 0; i < in.records; ++i) {
            auto r = decode(rest, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record did not decode");
            benchmark::DoNotOptimize(value);
            rest = rest.subspan(r.offset);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(in.records));
    state.counters["records"] = static_cast<double>(in.records);
}

const input &schema_input()
{
    static const input in = fill([](std::vector<std::byte> &out, const record &r) { cbor::schema::encode(out, r); });
    return in;
}
const input &structs_input()
{
    static const input in = fill([](std::vector<std::byte> &out, const record &r) { cbor::structs::encode(out, r); });
    return in;
}

void schema_decode(benchmark::State &state)
{
    read_each_record(state, schema_input(),
                     [](std::span<const std::byte> from, record &to) { return cbor::schema::decode(from, to); });
}
void schema_unverified_decode(benchmark::State &state)
{
    read_each_record(state, schema_input(),
                     [](std::span<const std::byte> from, record &to) { return cbor::schema::unverified_decode(from, to); });
}
void structs_decode(benchmark::State &state)
{
    read_each_record(state, structs_input(),
                     [](std::span<const std::byte> from, record &to) { return cbor::structs::decode(from, to); });
}

BENCHMARK(schema_decode);
BENCHMARK(schema_unverified_decode);
BENCHMARK(structs_decode);

}

BENCHMARK_MAIN();
