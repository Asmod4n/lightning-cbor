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

#include <array>
#include <bit>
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

// One arm for each binary: the macro of the build names the object that a record is read into. With no macro
// it is the struct itself, read by cbor::schema::decode. ARM_ARCHIVED reads into cbor::schema::archived, and
// ARM_COPY copies the bytes of the record after the same bounds check, with no compare of the heads. ARM_VIEW
// checks the record with cbor::schema::access and loads from the bytes where they stand.
#if defined(ARM_COPY)
constexpr std::size_t size_of_a_record = 3 + 1 + 5 + 9 + 1 + 5 + 3 + 9;
constexpr std::size_t place_of_the_count = 3 + 1 + 5 + 9 + 1 + 1;
using object = std::array<std::byte, size_of_a_record>;
object an_object() { return {}; }
cbor::decode_result read_into(std::span<const std::byte> from, object &to)
{
    if (from.size() < size_of_a_record) [[unlikely]]
        return {from.size(), cbor::errc::unexpected_end};
    std::ranges::copy(from.first<size_of_a_record>(), to.begin());
    return {size_of_a_record, cbor::errc{}};
}
std::uint32_t count_of(const object &from)
{
    std::array<std::byte, sizeof(std::uint32_t)> bytes{};
    std::ranges::copy(std::span{from}.subspan<place_of_the_count, sizeof(std::uint32_t)>(), bytes.begin());
    return std::byteswap(std::bit_cast<std::uint32_t>(bytes));
}
#elif defined(ARM_VIEW)
using object = cbor::schema::archived_view<record>;
std::uint32_t count_of(const object &from) { return from.get<"$.count">(); }
double sum_of_every_member(const object &from)
{
    return static_cast<double>(from.get<"$.id">()) + from.get<"$.price">() + (from.get<"$.ok">() ? 1.0 : 0.0) +
           static_cast<double>(from.get<"$.count">()) + static_cast<double>(from.get<"$.kind">()) +
           static_cast<double>(from.get<"$.stamp">());
}
#elif defined(ARM_ARCHIVED)
using object = cbor::schema::archived<record>;
object an_object() { return object{record{}}; }
cbor::decode_result read_into(std::span<const std::byte> from, object &to) { return cbor::schema::decode(from, to); }
std::uint32_t count_of(const object &from) { return from.get<"$.count">(); }
double sum_of_every_member(const object &from)
{
    return static_cast<double>(from.get<"$.id">()) + from.get<"$.price">() + (from.get<"$.ok">() ? 1.0 : 0.0) +
           static_cast<double>(from.get<"$.count">()) + static_cast<double>(from.get<"$.kind">()) +
           static_cast<double>(from.get<"$.stamp">());
}
#else
using object = record;
object an_object() { return {}; }
cbor::decode_result read_into(std::span<const std::byte> from, object &to) { return cbor::schema::decode(from, to); }
std::uint32_t count_of(const object &from) { return from.count; }
double sum_of_every_member(const object &from)
{
    return static_cast<double>(from.id) + from.price + (from.ok ? 1.0 : 0.0) + static_cast<double>(from.count) +
           static_cast<double>(from.kind) + static_cast<double>(from.stamp);
}
#endif

template <class Use> void read_each_record_into_the_object(benchmark::State &state, Use use)
{
    const input &in = schema_input();
#if !defined(ARM_VIEW)
    object value = an_object();
#endif
    for (auto _ : state) {
        std::span<const std::byte> rest{in.bytes};
        for (std::size_t i = 0; i < in.records; ++i) {
#if defined(ARM_VIEW)
            const auto value = cbor::schema::access<record>(rest);
            if (!value) [[unlikely]]
                throw std::logic_error("bench: a record did not decode");
            use(*value);
            rest = rest.subspan(value->as_bytes().size());
#else
            auto r = read_into(rest, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record did not decode");
            use(value);
            rest = rest.subspan(r.offset);
#endif
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(in.records));
    state.counters["records"] = static_cast<double>(in.records);
}

#if !defined(ARM_VIEW)
void keep_the_object(benchmark::State &state)
{
    read_each_record_into_the_object(state, [](object &value) { benchmark::DoNotOptimize(value); });
}
BENCHMARK(keep_the_object);
#endif
void use_one_member(benchmark::State &state)
{
    read_each_record_into_the_object(state, [](const object &value) {
        std::uint32_t count = count_of(value);
        benchmark::DoNotOptimize(count);
    });
}
#if !defined(ARM_COPY)
void use_every_member(benchmark::State &state)
{
    read_each_record_into_the_object(state, [](const object &value) {
        double sum = sum_of_every_member(value);
        benchmark::DoNotOptimize(sum);
    });
}
BENCHMARK(use_every_member);
#endif
BENCHMARK(use_one_member);
BENCHMARK(schema_decode);
BENCHMARK(schema_unverified_decode);
BENCHMARK(structs_decode);

}

BENCHMARK_MAIN();
