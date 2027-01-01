// The bench of cbor::structs::parse_edn over texts of about COLD_BYTES characters, each into a list of C++ values.
// The source of the parser of the same commit is a part of this file, so both arms build it with the same flags.
// records: objects of eight members, and the struct has each of them.
// two_members_of_eight: the same text, and the struct has two of the members.
// compact: objects with an array and an object inside.
// texts_with_escapes: objects where one of two texts has escapes.
// times: objects with a time in the notation of CBOR, which JSON does not have.
// integers and doubles: one array of numbers.
// one_small_object: a text of 24 characters.
#include <../src/parse_edn.cpp>
#include <../src/edn_at_path.cpp>
#if __has_include(<../src/ip.cpp>)
#include <../src/ip.cpp>
#endif

#include <cbor/chrono.hpp>

#include <benchmark/benchmark.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

struct file {
    std::string name;
    std::string type;
    std::uint32_t size = 0;
    std::uint32_t mode = 0;
    std::string user;
    std::uint32_t links = 0;
    bool hidden = false;
    std::string modified;
};
struct size_of_a_file {
    std::string name;
    std::uint32_t size = 0;
};
struct owner_of_a_car {
    std::string name;
    bool old = false;
    std::optional<std::string> note;
};
struct car {
    std::string make;
    std::string model;
    std::uint32_t year = 0;
    std::vector<double> weight;
    double price = 0;
    owner_of_a_car owner;
};
struct line {
    std::string user;
    std::string text;
};
struct event {
    std::chrono::sys_seconds time;
    std::uint32_t number = 0;
};
struct small {
    std::uint32_t id = 0;
    bool ok = false;
};

namespace
{

constexpr std::uint32_t step_of_a_number = 7919;

template <class Item> std::string array_of(Item item)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    const std::size_t wanted = std::stoull(std::string{given});
    std::string text{"["};
    for (std::uint32_t i = 0; text.size() < wanted; ++i) {
        if (i != 0)
            text += ", ";
        text += item(i);
    }
    return text += "]";
}

std::string record(std::uint32_t i)
{
    return std::format(R"({{"name": "file {}.txt", "type": "file", "size": {}, "mode": 420, "user": "root", )"
                       R"("links": {}, "hidden": {}, "modified": "2026-12-{:02}T15:12:07Z"}})",
                       i, i * step_of_a_number, 1 + i % 3, i % 5 == 0, 1 + i % 28);
}
std::string compact_object(std::uint32_t i)
{
    return std::format(R"({{"make":"Toyota","model":"Camry {}","year":{},"weight":[{},{:.1f}],"price":{:.2f},)"
                       R"("owner":{{"name":"A. Person","old":{},"note":null}}}})",
                       i, 1990 + i % 35, i * step_of_a_number % 3000, 1.5 + i % 90, 19999.99 + i, i % 2 == 0);
}
std::string line_with_escapes(std::uint32_t i)
{
    return std::format(R"({{"user": "somebody", "text": "the \"text\" {} of\nsome words"}})", i);
}
std::string event_with_a_time(std::uint32_t i)
{
    return std::format(R"({{"time": DT'2026-12-{:02}T15:12:07Z', "number": {}}})", 1 + i % 28, i);
}

template <class T> void parses(benchmark::State &state, const std::string &text)
{
    T value;
    for (auto _ : state) {
        if (cbor::structs::parse_edn(text, value).ec != cbor::errc{}) [[unlikely]]
            throw std::logic_error("bench: a text was not read");
        benchmark::DoNotOptimize(&value);
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(state.iterations() * static_cast<benchmark::IterationCount>(text.size()));
}

void records(benchmark::State &state) { parses<std::vector<file>>(state, array_of(record)); }
void two_members_of_eight(benchmark::State &state) { parses<std::vector<size_of_a_file>>(state, array_of(record)); }
void compact(benchmark::State &state) { parses<std::vector<car>>(state, array_of(compact_object)); }
void texts_with_escapes(benchmark::State &state) { parses<std::vector<line>>(state, array_of(line_with_escapes)); }
void times(benchmark::State &state) { parses<std::vector<event>>(state, array_of(event_with_a_time)); }
void integers(benchmark::State &state)
{
    parses<std::vector<std::uint32_t>>(state,
                                       array_of([](std::uint32_t i) { return std::to_string(i * step_of_a_number); }));
}
void doubles(benchmark::State &state)
{
    parses<std::vector<double>>(state, array_of([](std::uint32_t i) { return std::format("{}", (i + 1) / 7.0); }));
}
void one_small_object(benchmark::State &state) { parses<small>(state, R"({"id": 1234, "ok": true})"); }

BENCHMARK(records);
BENCHMARK(two_members_of_eight);
BENCHMARK(compact);
BENCHMARK(texts_with_escapes);
BENCHMARK(times);
BENCHMARK(integers);
BENCHMARK(doubles);
BENCHMARK(one_small_object);

}

BENCHMARK_MAIN();
