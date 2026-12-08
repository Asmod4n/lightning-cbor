// The bench of encode in cbor::schema for a std::vector of structs of a fixed size, by the count of the structs:
// 1, 2, 4, 16 and 1000. A short sequence shows what the first elements cost; the long one shows the cost of one
// element. record: 40 bytes in memory and 36 on the wire. of_every_kind: 56 bytes in memory and 48 on the wire,
// with signed integers, a nested struct, a std::array and a time. of_fixed_size: five numbers, with the counts
// 1 to 6, 8 and 16, encode and decode, for the count of structs at which the byte shuffle starts to gain (owner,
// 2026-12-08). Each row encodes as many times as fill
// COLD_BYTES, into a std::vector that keeps its memory. -DCBOR_PREFER_VECTOR_WIDTH=<bits> caps the width of
// the vectors that the library uses. The rows with a_page take the greatest count of structs whose message
// fills at most one page of 4096 bytes; decode checks each head, unverified_decode checks the bounds only. The
// counter messages_for_each_iteration and the time of an iteration give the messages for each second.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace schema_sequences_of_structs
{

struct record {
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
    bool operator==(const record &) const = default;
};
enum class shade : std::int16_t { dark = -300, light = 300 };
struct place {
    std::int8_t row;
    std::int32_t column;
    bool operator==(const place &) const = default;
};
struct of_every_kind {
    std::int8_t small;
    shade tone;
    place where;
    std::array<std::int16_t, 3> three;
    float ratio;
    std::chrono::sys_seconds at;
    bool on;
    std::nullptr_t nothing;
    std::uint8_t last;
    bool operator==(const of_every_kind &) const = default;
};
struct of_fixed_size {
    std::uint32_t id;
    std::int64_t stamp;
    double price;
    bool ok;
    std::uint16_t kind;
    bool operator==(const of_fixed_size &) const = default;
};
template <class E> struct in_a_vector {
    std::vector<E> elements;
};

}
CBOR_DEFINE_TYPE_MEMBERS(schema_sequences_of_structs::of_fixed_size, 2005);
CBOR_DEFINE_TYPE_MEMBERS(schema_sequences_of_structs::record, 2001);
CBOR_DEFINE_TYPE_MEMBERS(schema_sequences_of_structs::place, 2002);
CBOR_DEFINE_TYPE_MEMBERS(schema_sequences_of_structs::of_every_kind, 2004);
template <class E> struct cbor::describe_members<schema_sequences_of_structs::in_a_vector<E>> {
    static constexpr std::uint64_t tag_number{2003};
};

namespace
{
using schema_sequences_of_structs::record, schema_sequences_of_structs::of_every_kind, schema_sequences_of_structs::in_a_vector,
    schema_sequences_of_structs::shade, schema_sequences_of_structs::place, schema_sequences_of_structs::of_fixed_size;

void fill(std::vector<of_fixed_size> &made, std::size_t i)
{
    const auto n = static_cast<std::uint32_t>(i);
    made.push_back(of_fixed_size{n * 7919U, n % 3 == 0 ? -std::int64_t{n} * 1000003 : std::int64_t{n} * 1000003,
                                 static_cast<double>(n) * 0.25, n % 2 == 0, static_cast<std::uint16_t>(n % 9)});
}

void fill(std::vector<record> &made, std::size_t i)
{
    const auto n = static_cast<std::uint32_t>(i);
    made.push_back(record{n * 7919U, static_cast<double>(n) * 0.5, n % 2 == 0, n + 3, static_cast<std::uint16_t>(n % 9),
                          n % 3 == 0 ? -std::int64_t{n} * 1000003 : std::int64_t{n} * 1000003});
}
void fill(std::vector<of_every_kind> &made, std::size_t i)
{
    const auto n = static_cast<std::int32_t>(i);
    const bool odd = n % 2 == 1;
    made.push_back(of_every_kind{static_cast<std::int8_t>(odd ? -n % 100 : n % 100),
                                 odd ? shade::dark : shade::light,
                                 place{static_cast<std::int8_t>(odd ? -1 : 1), odd ? -n * 1009 : n * 1009},
                                 {static_cast<std::int16_t>(-n), static_cast<std::int16_t>(n), std::int16_t{-32768}},
                                 static_cast<float>(n) * 1.5F,
                                 std::chrono::sys_seconds{std::chrono::seconds{std::int64_t{1765000000} + n}},
                                 odd,
                                 nullptr,
                                 static_cast<std::uint8_t>(n)});
}

template <class E> void encode(benchmark::State &state)
{
    in_a_vector<E> value;
    for (std::size_t i = 0; i < static_cast<std::size_t>(state.range(0)); ++i)
        fill(value.elements, i);
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    in_a_vector<E> read;
    const auto result = cbor::schema::decode(message, read);
    if (!result || read.elements != value.elements)
        throw std::logic_error("bench: the values are not the ones that were written");
    const std::size_t count = static_cast<std::size_t>(std::stoull(std::string{given})) / message.size();
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(count));
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

constexpr std::size_t bytes_of_a_page = 4096;

template <class E> in_a_vector<E> as_many_as_fill_a_page()
{
    in_a_vector<E> value;
    std::vector<std::byte> message;
    for (std::size_t i = 0;; ++i) {
        fill(value.elements, i);
        message.clear();
        cbor::schema::encode(message, value);
        if (message.size() > bytes_of_a_page) {
            value.elements.pop_back();
            return value;
        }
    }
}

std::size_t count_of_messages_in_the_cold_bytes(std::size_t size_of_a_message)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / size_of_a_message;
}

template <class E> void encode_a_page(benchmark::State &state)
{
    const in_a_vector<E> value = as_many_as_fill_a_page<E>();
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    const std::size_t count = count_of_messages_in_the_cold_bytes(message.size());
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
    state.counters["structs_of_the_message"] = static_cast<double>(value.elements.size());
    state.counters["messages_for_each_iteration"] = static_cast<double>(count);
}

template <class E, class Read> void read_a_page(benchmark::State &state, Read read)
{
    const in_a_vector<E> value = as_many_as_fill_a_page<E>();
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    const std::vector<std::vector<std::byte>> all(count_of_messages_in_the_cold_bytes(message.size()), message);
    in_a_vector<E> filled;
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            if (!read(copy, filled)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(filled);
        }
    }
    if (filled.elements != value.elements)
        throw std::logic_error("bench: the values are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
    state.counters["structs_of_the_message"] = static_cast<double>(value.elements.size());
    state.counters["messages_for_each_iteration"] = static_cast<double>(all.size());
}
template <class E> void decode_a_page(benchmark::State &state)
{
    read_a_page<E>(state, [](const std::vector<std::byte> &from, in_a_vector<E> &to) {
        const auto result = cbor::schema::decode(from, to);
        return static_cast<bool>(result);
    });
}
template <class E> void unverified_decode_a_page(benchmark::State &state)
{
    read_a_page<E>(state, [](const std::vector<std::byte> &from, in_a_vector<E> &to) {
        const auto result = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(result);
    });
}

BENCHMARK(encode_a_page<record>)->Name("encode_a_page_of_records");
BENCHMARK(decode_a_page<record>)->Name("decode_a_page_of_records");
BENCHMARK(unverified_decode_a_page<record>)->Name("unverified_decode_a_page_of_records");
BENCHMARK(encode_a_page<of_every_kind>)->Name("encode_a_page_of_structs_of_every_kind");
BENCHMARK(decode_a_page<of_every_kind>)->Name("decode_a_page_of_structs_of_every_kind");
BENCHMARK(unverified_decode_a_page<of_every_kind>)->Name("unverified_decode_a_page_of_structs_of_every_kind");
template <class E> void decode(benchmark::State &state)
{
    in_a_vector<E> value;
    for (std::size_t i = 0; i < static_cast<std::size_t>(state.range(0)); ++i)
        fill(value.elements, i);
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    const std::vector<std::vector<std::byte>> all(count_of_messages_in_the_cold_bytes(message.size()), message);
    in_a_vector<E> filled;
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            const auto result = cbor::schema::decode(copy, filled);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(filled);
        }
    }
    if (filled.elements != value.elements)
        throw std::logic_error("bench: the values are not the ones that were written");
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

BENCHMARK(encode<of_fixed_size>)->Name("encode_structs_of_fixed_size")->DenseRange(1, 6)->Arg(8)->Arg(16);
BENCHMARK(decode<of_fixed_size>)->Name("decode_structs_of_fixed_size")->DenseRange(1, 6)->Arg(8)->Arg(16);
BENCHMARK(encode<record>)->Name("encode_records")->Arg(1)->Arg(2)->Arg(4)->Arg(16)->Arg(1000);
BENCHMARK(encode<of_every_kind>)->Name("encode_structs_of_every_kind")->Arg(1)->Arg(2)->Arg(4)->Arg(16)->Arg(1000);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
