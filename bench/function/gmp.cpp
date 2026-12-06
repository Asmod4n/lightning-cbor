// The bench of an mpz_class of GMP in cbor::structs against the calls of GMP that a program without this library
// makes for the same bytes. Run it with BENCH_IMAGE=bignums LIBRARIES="-lgmpxx -lgmp". One number of 17 bytes and
// one of 1000 bytes, each written as a bignum (RFC 8949, section 3.4.3). Each row handles as many copies of the
// message as fill COLD_BYTES, each copy in a block of its own, so the bytes do not all lie at one alignment.
// decode: cbor::structs::decode into an mpz_class. import: mpz_import of the content of the byte string, with
// words of 1 byte, as the manual of GMP shows it for bytes of any alignment. encode: cbor::structs::encode into a
// std::vector that keeps its memory. export: mpz_export of the number into a std::vector of its size.
#define WITH_GMP
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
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

constexpr int most_significant_word_first = 1;
constexpr std::size_t words_of_one_byte = 1;
constexpr int native_byte_order = 0;
constexpr std::size_t no_nail_bits = 0;
constexpr int base_two = 2;
constexpr std::size_t bits_of_a_byte = 8;

mpz_class the_number_of(std::size_t bytes)
{
    mpz_class number{0xA5};
    for (std::size_t i = 1; i < bytes; ++i)
        number = number * 256 + static_cast<unsigned long>((i * 131) % 251);
    return number;
}

std::vector<std::vector<std::byte>> the_messages_of(std::size_t bytes)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    std::vector<std::byte> message;
    cbor::structs::encode(message, the_number_of(bytes));
    return std::vector<std::vector<std::byte>>(static_cast<std::size_t>(std::stoull(std::string{given})) / message.size(), message);
}

void decode(benchmark::State &state)
{
    const auto bytes = static_cast<std::size_t>(state.range(0));
    const std::vector<std::vector<std::byte>> all = the_messages_of(bytes);
    mpz_class value;
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            auto r = cbor::structs::decode(copy, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(value);
        }
    }
    if (value != the_number_of(bytes))
        throw std::logic_error("bench: the number is not the one that was written");
    state.counters["bytes_of_the_message"] = static_cast<double>(all.front().size());
}

void import_with_gmp(benchmark::State &state)
{
    const auto bytes = static_cast<std::size_t>(state.range(0));
    const std::vector<std::vector<std::byte>> all = the_messages_of(bytes);
    mpz_class value;
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            const std::span<const std::byte> content = std::span{copy}.last(bytes);
            mpz_import(value.get_mpz_t(), content.size(), most_significant_word_first, words_of_one_byte, native_byte_order,
                       no_nail_bits, content.data());
            benchmark::DoNotOptimize(value);
        }
    }
    if (value != the_number_of(bytes))
        throw std::logic_error("bench: the number is not the one that was written");
}

void encode(benchmark::State &state)
{
    const auto bytes = static_cast<std::size_t>(state.range(0));
    const mpz_class value = the_number_of(bytes);
    const std::size_t count = the_messages_of(bytes).size();
    std::vector<std::byte> message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::structs::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
}

void export_with_gmp(benchmark::State &state)
{
    const auto bytes = static_cast<std::size_t>(state.range(0));
    const mpz_class value = the_number_of(bytes);
    const std::size_t count = the_messages_of(bytes).size();
    std::vector<std::byte> message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            message.resize((mpz_sizeinbase(value.get_mpz_t(), base_two) + bits_of_a_byte - 1) / bits_of_a_byte);
            mpz_export(message.data(), nullptr, most_significant_word_first, words_of_one_byte, native_byte_order, no_nail_bits,
                       value.get_mpz_t());
            benchmark::DoNotOptimize(message);
        }
    }
}

BENCHMARK(decode)->Name("decode_mpz_class")->Arg(17)->Arg(1000);
BENCHMARK(import_with_gmp)->Name("mpz_import")->Arg(17)->Arg(1000);
BENCHMARK(encode)->Name("encode_mpz_class")->Arg(17)->Arg(1000);
BENCHMARK(export_with_gmp)->Name("mpz_export")->Arg(17)->Arg(1000);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
