// The bench of plain CBOR for a few fields out of a large document: twitter.json of the release v9.1.0 of Glaze
// (tests/mock_json_test/json, 100 tweets, 430433 bytes) as CBOR, written by cbor2 from that file with
// cbor2.dumps(json.load(file)); the run finds it at /others/twitter/twitter.cbor (376327 bytes).
// seven_fields_by_several_paths: one call of cbor::structs::at_path with seven paths: the text and the handle of the
//   first tweet, the time of the 51st, the id and the name of the last, and two numbers of the search metadata,
//   which stand behind every tweet.
// seven_fields_by_single_paths: the same seven fields by seven calls with one path each.
// every_tweet_as_a_struct: cbor::structs::decode into a struct that names only the time, the text, and the name
//   and the handle of the author of each tweet.
// every_tweet_by_a_wildcard: cbor::structs::at_path<"$.statuses[*]"> with a function object that takes such a struct.
// every_tweet_by_a_wildcard_and_four_paths: cbor::structs::at_path<"$.statuses[*]", ...> with the four fields as four
//   further paths and a function object with four parameters.
// Every row fills views and copies no text. Each row reads as many copies of the document as fill COLD_BYTES,
// each copy in a block of its own.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace twitter
{

struct account {
    std::string_view name;
    std::string_view screen_name;
};
struct tweet {
    std::string_view created_at;
    std::string_view text;
    account user;
};
struct timeline {
    std::vector<tweet> statuses;
};

}

namespace
{
using twitter::timeline, twitter::tweet;

constexpr std::size_t count_of_tweets = 100;

const std::vector<std::vector<char>> &the_copies()
{
    static const std::vector<std::vector<char>> copies = [] {
        std::ifstream file{"/others/twitter/twitter.cbor", std::ios::binary};
        if (!file)
            throw std::logic_error("bench: /others/twitter/twitter.cbor is not there");
        const std::vector<char> document{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
        char const *const given = std::getenv("COLD_BYTES");
        if (given == nullptr)
            throw std::logic_error("bench: COLD_BYTES is not set");
        const std::size_t count = std::max<std::size_t>(1, static_cast<std::size_t>(std::stoull(std::string{given})) / document.size());
        return std::vector<std::vector<char>>(count, document);
    }();
    return copies;
}

struct seven_fields {
    std::string_view first_text;
    std::string_view first_handle;
    std::string_view time_of_the_51st;
    std::uint64_t last_id = 0;
    std::string_view last_name;
    std::uint64_t count = 0;
    std::uint64_t max_id = 0;
};

void check(const seven_fields &read)
{
    if (read.first_text.empty() || read.first_handle.empty() || read.time_of_the_51st.empty() || read.last_id == 0 ||
        read.last_name.empty() || read.count != count_of_tweets || read.max_id == 0)
        throw std::logic_error("bench: a field of the seven was not read");
}

void seven_fields_by_several_paths(benchmark::State &state)
{
    const std::vector<std::vector<char>> &all = the_copies();
    seven_fields read;
    for (auto _ : state) {
        for (const std::vector<char> &copy : all) {
            const auto result = cbor::structs::at_path<"$.statuses[0].text", "$.statuses[0].user.screen_name", "$.statuses[50].created_at",
                                              "$.statuses[99].id", "$.statuses[99].user.name", "$.search_metadata.count",
                                              "$.search_metadata.max_id">(copy, read.first_text, read.first_handle, read.time_of_the_51st,
                                                                          read.last_id, read.last_name, read.count, read.max_id);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: the document was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    check(read);
    state.counters["copies_for_each_iteration"] = static_cast<double>(all.size());
}

void seven_fields_by_single_paths(benchmark::State &state)
{
    const std::vector<std::vector<char>> &all = the_copies();
    seven_fields read;
    for (auto _ : state) {
        for (const std::vector<char> &copy : all) {
            const auto a = cbor::structs::at_path<"$.statuses[0].text">(copy, read.first_text);
            const auto b = cbor::structs::at_path<"$.statuses[0].user.screen_name">(copy, read.first_handle);
            const auto c = cbor::structs::at_path<"$.statuses[50].created_at">(copy, read.time_of_the_51st);
            const auto d = cbor::structs::at_path<"$.statuses[99].id">(copy, read.last_id);
            const auto e = cbor::structs::at_path<"$.statuses[99].user.name">(copy, read.last_name);
            const auto f = cbor::structs::at_path<"$.search_metadata.count">(copy, read.count);
            const auto g = cbor::structs::at_path<"$.search_metadata.max_id">(copy, read.max_id);
            if (!(a && b && c && d && e && f && g)) [[unlikely]]
                throw std::logic_error("bench: the document was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    check(read);
}

void every_tweet_as_a_struct(benchmark::State &state)
{
    const std::vector<std::vector<char>> &all = the_copies();
    timeline read;
    for (auto _ : state) {
        for (const std::vector<char> &copy : all) {
            const auto result = cbor::structs::decode(copy, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: the document was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (read.statuses.size() != count_of_tweets)
        throw std::logic_error("bench: not every tweet was read");
}

void every_tweet_by_a_wildcard(benchmark::State &state)
{
    const std::vector<std::vector<char>> &all = the_copies();
    std::size_t tweets = 0;
    std::size_t bytes_of_text = 0;
    for (auto _ : state) {
        for (const std::vector<char> &copy : all) {
            tweets = 0;
            const auto result = cbor::structs::at_path<"$.statuses[*]">(copy, [&](const tweet &one) {
                ++tweets;
                bytes_of_text += one.text.size() + one.created_at.size() + one.user.name.size() + one.user.screen_name.size();
            });
            if (!result) [[unlikely]]
                throw std::logic_error("bench: the document was refused");
            benchmark::DoNotOptimize(bytes_of_text);
        }
    }
    if (tweets != count_of_tweets)
        throw std::logic_error("bench: not every tweet was read");
}

void every_tweet_by_a_wildcard_and_four_paths(benchmark::State &state)
{
    const std::vector<std::vector<char>> &all = the_copies();
    std::size_t tweets = 0;
    std::size_t bytes_of_text = 0;
    for (auto _ : state) {
        for (const std::vector<char> &copy : all) {
            tweets = 0;
            const auto result = cbor::structs::at_path<"$.statuses[*]", "$.created_at", "$.text", "$.user.name", "$.user.screen_name">(
                copy, [&](std::string_view created_at, std::string_view text, std::string_view name, std::string_view screen_name) {
                    ++tweets;
                    bytes_of_text += text.size() + created_at.size() + name.size() + screen_name.size();
                });
            if (!result) [[unlikely]]
                throw std::logic_error("bench: the document was refused");
            benchmark::DoNotOptimize(bytes_of_text);
        }
    }
    if (tweets != count_of_tweets)
        throw std::logic_error("bench: not every tweet was read");
}

BENCHMARK(every_tweet_by_a_wildcard_and_four_paths);
BENCHMARK(seven_fields_by_several_paths);
BENCHMARK(seven_fields_by_single_paths);
BENCHMARK(every_tweet_as_a_struct);
BENCHMARK(every_tweet_by_a_wildcard);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
