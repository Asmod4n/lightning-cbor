// The bench of the containers of one wire form in cbor::schema: a std::vector against a std::deque or a
// std::list of the same 1000 elements. Both arms are built from one commit; the flag -DSEQUENCE=std::deque or
// -DSEQUENCE=std::list, given to arm b only, names the container of arm b, and arm a has a std::vector. The bytes
// of both arms are the same. numbers: floats, a typed array of RFC 8746. points: structs of a fixed size.
// texts: texts of 8 characters behind a table of offsets. Each row handles as many copies of the message as fill
// COLD_BYTES, at least one, each copy in a block of its own. decode checks each head; unverified_decode checks the bounds only;
// encode writes into a std::vector that keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <list>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#if !defined(SEQUENCE)
#define SEQUENCE std::vector
#endif

namespace schema_sequences
{

struct point {
    std::int32_t x;
    std::int32_t y;
    bool operator==(const point &) const = default;
};
struct numbers {
    SEQUENCE<float> values;
};
struct points {
    SEQUENCE<point> values;
};
struct texts {
    SEQUENCE<std::string> values;
};

}
CBOR_DEFINE_TYPE(schema_sequences::point, 2001);
CBOR_DEFINE_TYPE(schema_sequences::numbers, 2002);
CBOR_DEFINE_TYPE(schema_sequences::points, 2003);
CBOR_DEFINE_TYPE(schema_sequences::texts, 2004);

namespace
{
using schema_sequences::numbers, schema_sequences::point, schema_sequences::points, schema_sequences::texts;

constexpr std::size_t count_of_elements = 1000;

void fill(numbers &made, std::size_t i) { made.values.push_back(static_cast<float>(i) * 1.5F); }
void fill(points &made, std::size_t i) { made.values.push_back(point{static_cast<std::int32_t>(i), -static_cast<std::int32_t>(i)}); }
void fill(texts &made, std::size_t i) { made.values.push_back("text" + std::to_string(1000 + i)); }

template <class Record> Record the_record()
{
    Record made;
    for (std::size_t i = 0; i < count_of_elements; ++i)
        fill(made, i);
    return made;
}

template <class Record> std::vector<std::vector<std::byte>> the_messages()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    std::vector<std::byte> message;
    cbor::schema::encode(message, the_record<Record>());
    const std::size_t count =
        std::max<std::size_t>(1, static_cast<std::size_t>(std::stoull(std::string{given})) / message.size());
    return std::vector<std::vector<std::byte>>(count, message);
}

template <class Record, class Read> void read_each_copy(benchmark::State &state, Read read)
{
    const std::vector<std::vector<std::byte>> all = the_messages<Record>();
    Record value{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            if (!read(std::span<const std::byte>{copy}, value)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(value);
        }
    }
    if (value.values != the_record<Record>().values)
        throw std::logic_error("bench: the values are not the ones that were written");
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(all.front().size());
}

template <class Record> void decode(benchmark::State &state)
{
    read_each_copy<Record>(state, [](std::span<const std::byte> from, Record &to) {
        auto r = cbor::schema::decode(from, to);
        return static_cast<bool>(r);
    });
}
template <class Record> void unverified_decode(benchmark::State &state)
{
    read_each_copy<Record>(state, [](std::span<const std::byte> from, Record &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(r);
    });
}
template <class Record> void encode(benchmark::State &state)
{
    const Record value = the_record<Record>();
    const std::size_t count = the_messages<Record>().size();
    std::vector<std::byte> message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
}

BENCHMARK(decode<numbers>)->Name("decode_numbers");
BENCHMARK(unverified_decode<numbers>)->Name("unverified_decode_numbers");
BENCHMARK(encode<numbers>)->Name("encode_numbers");
BENCHMARK(decode<points>)->Name("decode_points");
BENCHMARK(unverified_decode<points>)->Name("unverified_decode_points");
BENCHMARK(encode<points>)->Name("encode_points");
BENCHMARK(decode<texts>)->Name("decode_texts");
BENCHMARK(unverified_decode<texts>)->Name("unverified_decode_texts");
BENCHMARK(encode<texts>)->Name("encode_texts");

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
