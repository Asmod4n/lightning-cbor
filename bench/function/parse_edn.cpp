// The bench of cbor::parse_edn over texts of about COLD_BYTES characters. The source of the parser of the same commit
// is a part of this file, so both arms build it with the same flags.
// records: objects of eight members, one behind the other, each on its own line, as a tool writes them.
// compact and pretty: one array of objects with texts, numbers, arrays and an object inside, without blanks and
//   with an indentation of two blanks.
// integers and doubles: one array of numbers.
// long_texts: one array of texts of 200 to 2000 plain characters.
// characters_of_several_octets: one array of texts with umlauts, characters of three octets and escapes.
// comments_and_tags: the parts of the notation that JSON does not have.
// one_small_object: a text of 24 characters.
#include <../src/parse_edn.cpp>
#if __has_include(<../src/ip.cpp>)
#include <../src/ip.cpp>
#endif

#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

constexpr std::uint32_t step_of_a_number = 7919;

std::size_t cold_bytes()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

template <class Item> std::string repeated(std::string_view front, std::string_view between, std::string_view back, Item item)
{
    std::string text{front};
    const std::size_t wanted = cold_bytes();
    for (std::uint32_t i = 0; text.size() < wanted; ++i) {
        if (i != 0)
            text += between;
        text += item(i);
    }
    return text += back;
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

std::string pretty_object(std::uint32_t i)
{
    return std::format("  {{\n    \"make\": \"Toyota\",\n    \"model\": \"Camry {}\",\n    \"year\": {},\n"
                       "    \"weight\": [\n      {},\n      {:.1f}\n    ],\n    \"price\": {:.2f},\n"
                       "    \"owner\": {{\n      \"name\": \"A. Person\",\n      \"old\": {},\n"
                       "      \"note\": null\n    }}\n  }}",
                       i, 1990 + i % 35, i * step_of_a_number % 3000, 1.5 + i % 90, 19999.99 + i, i % 2 == 0);
}

std::string long_text(std::uint32_t i)
{
    std::string text{'"'};
    text.append(200 + i * step_of_a_number % 1800, 'a');
    return text += '"';
}

std::string text_of_several_octets(std::uint32_t i)
{
    return std::format("\"Stra\u00dfe {} \u00fcber \u6771\u4eac\\n sch\u00f6n \\\"Zitat\\\" na\u00efve \u65e5\u672c\u8a9e\"", i);
}

std::string item_of_the_notation(std::uint32_t i)
{
    return std::format("1({}) / a comment /, h'0102 0304', {{_ 1: 'text'}}, 0x{:x}", i, i * step_of_a_number);
}

void parses(benchmark::State &state, const std::string &text)
{
    std::vector<std::byte> message;
    for (auto _ : state) {
        message.clear();
        if (cbor::parse_edn(message, text).ec != cbor::errc{}) [[unlikely]]
            throw std::logic_error("bench: a text was not read");
        benchmark::DoNotOptimize(message.data());
        benchmark::ClobberMemory();
    }
    state.SetBytesProcessed(state.iterations() * static_cast<benchmark::IterationCount>(text.size()));
}

void records(benchmark::State &state) { parses(state, repeated("", "\n", "\n", record)); }
void compact(benchmark::State &state) { parses(state, repeated("[", ",", "]", compact_object)); }
void pretty(benchmark::State &state) { parses(state, repeated("[\n", ",\n", "\n]\n", pretty_object)); }
void integers(benchmark::State &state)
{
    parses(state, repeated("[", ",", "]", [](std::uint32_t i) { return std::to_string(i * step_of_a_number); }));
}
void doubles(benchmark::State &state)
{
    parses(state, repeated("[", ",", "]", [](std::uint32_t i) { return std::format("{}", (i + 1) / 7.0); }));
}
void long_texts(benchmark::State &state) { parses(state, repeated("[", ",", "]", long_text)); }
void characters_of_several_octets(benchmark::State &state)
{
    parses(state, repeated("[", ", ", "]", text_of_several_octets));
}
void comments_and_tags(benchmark::State &state) { parses(state, repeated("[", ", ", "]", item_of_the_notation)); }
void one_small_object(benchmark::State &state) { parses(state, R"({"id": 1234, "ok": true})"); }

BENCHMARK(records);
BENCHMARK(compact);
BENCHMARK(pretty);
BENCHMARK(integers);
BENCHMARK(doubles);
BENCHMARK(long_texts);
BENCHMARK(characters_of_several_octets);
BENCHMARK(comments_and_tags);
BENCHMARK(one_small_object);

}

BENCHMARK_MAIN();
