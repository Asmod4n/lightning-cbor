// The driver of this library in the bench across languages. One process reads the message file and measures two
// rows: decode into a struct with typed members, and encode of that struct into a buffer that keeps its memory.
// The macro TEXT names the type of a text member: std::string (owned), std::string_view (borrowed, a view of the
// message) or std::u8string (owned, and checked to be UTF-8 in a hardened build with simdutf).
// usage: driver <message file> <warm-up milliseconds>
// It prints one line "check ...", then one line "decode <ns for each record>" and one line "encode <ns for each
// record>" for each sample.
#include <benchmark/benchmark.h>
#include <cbor/chrono.hpp>
#include <cbor/structs.hpp>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <print>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct address_of_a_log {
    std::uint8_t x0;
    std::uint8_t x1;
    std::uint8_t x2;
    std::uint8_t x3;
};

struct log_line {
    address_of_a_log address;
    TEXT identity;
    TEXT userid;
    TEXT date;
    TEXT request;
    std::uint16_t code;
    std::uint64_t size;
};

struct log_lines {
    std::vector<log_line> logs;
};

constexpr int count_of_samples = 7;
constexpr std::chrono::milliseconds time_of_a_sample{50};

template <class Pass>
void print_the_samples(const char *row, std::chrono::milliseconds warm_up, std::size_t records, Pass pass)
{
    using clock = std::chrono::steady_clock;
    for (const auto start = clock::now(); clock::now() - start < warm_up;)
        pass();
    for (int sample = 0; sample < count_of_samples; ++sample) {
        std::uint64_t passes = 0;
        const auto start = clock::now();
        auto now = start;
        do {
            pass();
            ++passes;
            now = clock::now();
        } while (now - start < time_of_a_sample);
        const double nanoseconds = std::chrono::duration<double, std::nano>(now - start).count();
        std::println("{} {:.2f}", row, nanoseconds / static_cast<double>(passes) / static_cast<double>(records));
    }
}

}

int main(int, char **argv)
{
    std::ifstream file{argv[1], std::ios::binary};
    const std::vector<char> message{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    const std::chrono::milliseconds warm_up{std::atoi(argv[2])};

    log_lines checked;
    const auto read = cbor::structs::decode(message, checked);
    if (!read) {
        std::println("check FAILED the decode gave an error at byte {}", read.offset);
        return 1;
    }
    std::uint64_t sum_of_sizes = 0;
    std::size_t bytes_of_text = 0;
    for (const log_line &line : checked.logs) {
        sum_of_sizes += line.size;
        bytes_of_text += line.identity.size() + line.userid.size() + line.date.size() + line.request.size();
    }
    std::vector<char> written;
    cbor::structs::encode(written, checked);
    std::println("check records {} sum_of_sizes {} bytes_of_text {} encoded_bytes {} encode_equals_the_message {}",
                 checked.logs.size(), sum_of_sizes, bytes_of_text, written.size(), written == message ? "yes" : "no");

    print_the_samples("decode", warm_up, checked.logs.size(), [&] {
        log_lines value;
        auto r = cbor::structs::decode(message, value);
        benchmark::DoNotOptimize(r);
        benchmark::DoNotOptimize(value);
    });
    print_the_samples("encode", warm_up, checked.logs.size(), [&] {
        written.clear();
        cbor::structs::encode(written, checked);
        benchmark::DoNotOptimize(written.data());
    });
}
