// The bench of cbor::schema against cbor::structs for the same records: uint32 id, double price, bool ok,
// uint32 count, uint16 kind, int64 stamp.
// schema_decode: cbor::schema::decode, which checks the head of each member and the range of each signed number.
// schema_unverified_decode: cbor::schema::unverified_decode, which checks only that the record lies inside the input.
// structs_decode: cbor::structs::decode of the same record as a map of six text keys, which checks every head,
//   finds each member by its name and refuses a repeated and a missing key.
// Each iteration reads every record of a buffer of COLD_BYTES bytes, one after the other, into one value.
#include "memory_probe.hpp"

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
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
};

}
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);
namespace
{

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

// change_one_member and change_three_members: give one member (count) or three members (id, count, kind) of each
// record in a buffer new values, where the bytes stand. A macro of the build chooses how. No macro: the program
// holds every struct in a std::vector that is filled at run time, changes the struct and encodes it whole.
// ARM_REPLACE: cbor::schema::replace_at_path, once for each member, with no struct held.
// ARM_DECODE_AND_ENCODE: cbor::schema::decode into the struct, the change, and cbor::schema::encode back.
template <std::size_t Members> void change_members(benchmark::State &state)
{
    std::vector<std::byte> bytes = schema_input().bytes;
    const std::size_t records = schema_input().records;
    constexpr std::size_t size_of_a_record = 36;
    if (bytes.size() != records * size_of_a_record)
        throw std::logic_error("bench: a record has another size");
    std::uint32_t round = 0;
    constexpr bool three = Members == 3;
#if !defined(ARM_REPLACE) && !defined(ARM_DECODE_AND_ENCODE)
    std::vector<record> held;
    for (std::size_t i = 0; i < records; ++i)
        held.push_back(the_record(static_cast<std::uint32_t>(i)));
#endif
    for (auto _ : state) {
        ++round;
        for (std::size_t i = 0; i < records; ++i) {
            const std::span<std::byte, size_of_a_record> one =
                std::span{bytes}.subspan(i * size_of_a_record).first<size_of_a_record>();
            const std::uint32_t count = round + static_cast<std::uint32_t>(i);
            const std::uint32_t id = count * step_of_the_id;
            const std::uint16_t kind = static_cast<std::uint16_t>(count % kinds);
#if defined(ARM_REPLACE)
            auto r = cbor::schema::replace_at_path<record, "$.count">(one, count);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record was refused");
            if constexpr (three) {
                auto of_the_id = cbor::schema::replace_at_path<record, "$.id">(one, id);
                auto of_the_kind = cbor::schema::replace_at_path<record, "$.kind">(one, kind);
                if (!of_the_id || !of_the_kind) [[unlikely]]
                    throw std::logic_error("bench: a record was refused");
            }
#elif defined(ARM_DECODE_AND_ENCODE)
            record value{};
            auto r = cbor::schema::decode(std::span<const std::byte>{one}, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record did not decode");
            value.count = count;
            if constexpr (three) {
                value.id = id;
                value.kind = kind;
            }
            auto w = cbor::schema::encode(one, value);
            if (!w) [[unlikely]]
                throw std::logic_error("bench: a record was not written");
#else
            record &mine = held[i];
            mine.count = count;
            if constexpr (three) {
                mine.id = id;
                mine.kind = kind;
            }
            auto w = cbor::schema::encode(one, mine);
            if (!w) [[unlikely]]
                throw std::logic_error("bench: a record was not written");
#endif
        }
        benchmark::DoNotOptimize(bytes.data());
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(records));
}
void change_one_member(benchmark::State &state)
{
    change_members<1>(state);
}
void change_three_members(benchmark::State &state)
{
    change_members<3>(state);
}
BENCHMARK(change_three_members);
BENCHMARK(change_one_member);
BENCHMARK(schema_decode);
BENCHMARK(schema_unverified_decode);
BENCHMARK(structs_decode);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
