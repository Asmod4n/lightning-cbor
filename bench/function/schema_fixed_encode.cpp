// The bench of the writes and reads that task 22 changes (2026-12-31).
// encode_*: cbor::schema::encode of a struct of a fixed size, one after the other into a buffer of COLD_BYTES
//   bytes. _span_of_byte and _span_of_char: into a part of the buffer. _vector_of_byte and _vector_of_char: at
//   the end of a std::vector that keeps its memory. small has six members (36 bytes), large has three small and
//   sixteen numbers.
// decode_variant_by_its_index: cbor::schema::decode of a std::vector of structs with a std::variant that has no
//   tag, of a text of 24 characters or a number, into one value that keeps its memory.
// decode_optional_tag: cbor::structs::decode of a std::vector of a struct with a cbor::optional_tag.
#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

struct small {
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
};
struct large {
    small a;
    small b;
    small c;
    std::array<std::uint32_t, 16> numbers;
};
struct entry {
    std::uint32_t id;
    std::variant<std::string, std::uint64_t> content;
};
struct entries {
    std::vector<entry> all;
};
struct point {
    std::uint32_t x;
    std::uint32_t y;
};
CBOR_DEFINE_TYPE(small, 4001);
CBOR_DEFINE_TYPE(large, 4002);
CBOR_DEFINE_TYPE(entry, 4003);
CBOR_DEFINE_TYPE(entries, 4004);
CBOR_DEFINE_TYPE(point, cbor::optional_tag{4005});

namespace
{

std::size_t cold_bytes()
{
    const char *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

void fill(small &value, std::uint32_t i)
{
    value = {i, i * 0.5, i % 2 == 0, i * 3, static_cast<std::uint16_t>(i), -std::int64_t{i}};
}
void fill(large &value, std::uint32_t i)
{
    fill(value.a, i);
    fill(value.b, i + 1);
    fill(value.c, i + 2);
    value.numbers.fill(i);
}

template <class T> std::vector<T> values(std::size_t size_of_one)
{
    std::vector<T> made(cold_bytes() / size_of_one);
    std::uint32_t i = 0;
    for (T &one : made)
        fill(one, i++);
    return made;
}

template <class T> std::size_t size_of_one()
{
    T value{};
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, value);
    return bytes.size();
}

template <class T, class B> void encode_into_a_span(benchmark::State &state)
{
    const std::size_t size = size_of_one<T>();
    const std::vector<T> all = values<T>(size);
    std::vector<B> bytes(all.size() * size);
    for (auto _ : state) {
        std::span<B> rest{bytes};
        for (const T &one : all) {
            const auto r = cbor::schema::encode(rest, one);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a value was not written");
            rest = rest.subspan(r.offset);
        }
        benchmark::DoNotOptimize(bytes);
    }
}

template <class T, class B> void encode_into_a_vector(benchmark::State &state)
{
    const std::vector<T> all = values<T>(size_of_one<T>());
    std::vector<B> bytes;
    for (auto _ : state) {
        bytes.clear();
        for (const T &one : all)
            cbor::schema::encode(bytes, one);
        benchmark::DoNotOptimize(bytes);
    }
}

void decode_variant(benchmark::State &state)
{
    const std::size_t bytes_of_one_entry = 48;
    entries written;
    for (std::uint32_t i = 0; i < cold_bytes() / bytes_of_one_entry; ++i) {
        entry one{i, std::uint64_t{i}};
        if (i % 2 == 0)
            one.content = std::string(24, 'x');
        written.all.push_back(one);
    }
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, written);
    entries value;
    for (auto _ : state) {
        const auto r = cbor::schema::decode(bytes, value);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: the message was refused");
        benchmark::DoNotOptimize(value);
    }
}

void decode_optional_tag(benchmark::State &state)
{
    const std::size_t bytes_of_one_point = 12;
    std::vector<point> written;
    for (std::uint32_t i = 0; i < cold_bytes() / bytes_of_one_point; ++i)
        written.push_back({i, i * 7});
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, written);
    std::vector<point> value;
    for (auto _ : state) {
        const auto r = cbor::structs::decode(bytes, value);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: the message was refused");
        benchmark::DoNotOptimize(value);
    }
}

BENCHMARK(encode_into_a_span<small, std::byte>)->Name("encode_small_span_of_byte");
BENCHMARK(encode_into_a_span<small, char>)->Name("encode_small_span_of_char");
BENCHMARK(encode_into_a_span<large, std::byte>)->Name("encode_large_span_of_byte");
BENCHMARK(encode_into_a_span<large, char>)->Name("encode_large_span_of_char");
BENCHMARK(encode_into_a_vector<small, std::byte>)->Name("encode_small_vector_of_byte");
BENCHMARK(encode_into_a_vector<small, char>)->Name("encode_small_vector_of_char");
BENCHMARK(encode_into_a_vector<large, char>)->Name("encode_large_vector_of_char");
BENCHMARK(decode_variant)->Name("decode_variant_by_its_index");
BENCHMARK(decode_optional_tag)->Name("decode_optional_tag");

} // namespace

BENCHMARK_MAIN();
