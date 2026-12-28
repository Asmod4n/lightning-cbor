// The bench of the reads that give a view into the message, and of the same reads into a std::string. The file
// compiles with two forms of the library. In the former form a view points into a message that stays where it is.
// In the present form the message moves into a cbor::owning, and it moves back after the read. Where the library
// has a decode that calls a function with the value, that form is measured in place of the owning.
// Each row reads every message of a buffer of COLD_BYTES bytes into one object that is used again.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace views
{

template <class Text> struct log_line {
    std::uint32_t address;
    Text identity;
    Text date;
    Text request;
    std::uint16_t code;
    std::uint64_t size;
};

template <class Text> struct log_lines {
    std::vector<log_line<Text>> lines;
};

}
template <class Text> struct cbor::describe_members<views::log_line<Text>> {
    static constexpr std::uint64_t tag{3700};
};
template <class Text> struct cbor::describe_members<views::log_lines<Text>> {
    static constexpr std::uint64_t tag{3701};
};

namespace
{
using views::log_line, views::log_lines;
using message = std::vector<std::byte>;

constexpr std::size_t count_of_lines = 20;

log_line<std::string> a_line()
{
    return {3232235777U, "a-user-of-the-machine", "2026-12-28T17:57:29Z", "GET /pictures/of/the/house.png HTTP/1.1", 200, 48213};
}
log_lines<std::string> many_lines()
{
    return {std::vector<log_line<std::string>>(count_of_lines, a_line())};
}

std::vector<message> copies_in_the_cold_bytes(const message &one)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return std::vector<message>(static_cast<std::size_t>(std::stoull(std::string{given})) / one.size(), one);
}

// The object that a read fills is T itself where the library reads T from a message that stays, else an owning.
template <class T, class Read>
concept reads_a_message_that_stays = requires(const message &from, T &to, Read read) { read(from, to); };

template <class T, class Read> void read_each_copy(benchmark::State &state, const message &one, Read read)
{
    std::vector<message> all = copies_in_the_cold_bytes(one);
    const auto stop_unless = [](const cbor::decode_result &result) {
        if (!result) [[unlikely]]
            throw std::logic_error("bench: a message was refused");
    };
    if constexpr (reads_a_message_that_stays<T, Read>) {
        T to{};
        for (auto _ : state) {
            for (const message &from : all) {
                stop_unless(read(from, to));
                benchmark::DoNotOptimize(to);
            }
        }
    } else if constexpr (requires { read.template during_a_call<T>(all.front(), [](const T &) {}); }) {
        const auto observe = [](const T &to) {
            const T *address = std::addressof(to);
            benchmark::DoNotOptimize(address);
        };
        for (auto _ : state)
            for (const message &from : all)
                stop_unless(read.template during_a_call<T>(from, observe));
    } else {
        cbor::owning<T> to;
        for (auto _ : state) {
            for (message &from : all) {
                stop_unless(read(std::move(from), to));
                benchmark::DoNotOptimize(to);
                from = std::move(to).base();
            }
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
}

template <class T> message by_structs(const T &value)
{
    message made;
    cbor::structs::encode(made, value);
    return made;
}
template <class T> message by_schema(const T &value)
{
    message made;
    cbor::schema::encode(made, value);
    return made;
}

struct structs_decode {
    template <class From, class To>
        requires requires(From &&from, To &to) { cbor::structs::decode(std::forward<From>(from), to).ec; }
    auto operator()(From &&from, To &to) const
    {
        return cbor::structs::decode(std::forward<From>(from), to);
    }
    template <class T, class Use>
        requires requires(const message &from, Use use) { cbor::structs::decode<T>(from, use).ec; }
    auto during_a_call(const message &from, Use use) const
    {
        return cbor::structs::decode<T>(from, use);
    }
};
struct structs_one_path {
    template <class From, class To>
        requires requires(From &&from, To &to) { cbor::structs::at_path<"$.request">(std::forward<From>(from), to).ec; }
    auto operator()(From &&from, To &to) const
    {
        return cbor::structs::at_path<"$.request">(std::forward<From>(from), to);
    }
};
struct schema_decode {
    template <class From, class To>
        requires requires(From &&from, To &to) { cbor::schema::decode(std::forward<From>(from), to).ec; }
    auto operator()(From &&from, To &to) const
    {
        return cbor::schema::decode(std::forward<From>(from), to);
    }
    template <class T, class Use>
        requires requires(const message &from, Use use) { cbor::schema::decode<T>(from, use).ec; }
    auto during_a_call(const message &from, Use use) const
    {
        return cbor::schema::decode<T>(from, use);
    }
};
struct schema_unverified_decode {
    template <class From, class To>
        requires requires(From &&from, To &to) { cbor::schema::unverified_decode(std::forward<From>(from), to).ec; }
    auto operator()(From &&from, To &to) const
    {
        return cbor::schema::unverified_decode(std::forward<From>(from), to);
    }
    template <class T, class Use>
        requires requires(const message &from, Use use) { cbor::schema::unverified_decode<T>(from, use).ec; }
    auto during_a_call(const message &from, Use use) const
    {
        return cbor::schema::unverified_decode<T>(from, use);
    }
};

using two_texts = std::tuple<std::string_view, std::string_view>;
struct structs_two_paths {
    template <class Text>
        requires requires(const message &from, Text &to) {
            cbor::structs::at_path<"$.identity", "$.request">(from, to, to).ec;
        }
    auto operator()(const message &from, std::tuple<Text, Text> &to) const
    {
        return cbor::structs::at_path<"$.identity", "$.request">(from, std::get<0>(to), std::get<1>(to));
    }
    template <class Texts>
        requires requires(message &from, cbor::owning<Texts> &to) {
            cbor::structs::at_path<"$.identity", "$.request">(std::move(from), to).ec;
        }
    auto operator()(message &&from, cbor::owning<Texts> &to) const
    {
        return cbor::structs::at_path<"$.identity", "$.request">(std::move(from), to);
    }
};

using line_of_views = log_line<std::string_view>;
using lines_of_views = log_lines<std::string_view>;
using lines_of_strings = log_lines<std::string>;

void structs_one_text_by_a_path_view(benchmark::State &state)
{
    read_each_copy<std::string_view>(state, by_structs(a_line()), structs_one_path{});
}
void structs_two_texts_by_paths_view(benchmark::State &state)
{
    read_each_copy<two_texts>(state, by_structs(a_line()), structs_two_paths{});
}
void structs_decode_line_view(benchmark::State &state)
{
    read_each_copy<line_of_views>(state, by_structs(a_line()), structs_decode{});
}
void structs_decode_20_lines_view(benchmark::State &state)
{
    read_each_copy<lines_of_views>(state, by_structs(many_lines()), structs_decode{});
}
void structs_decode_20_lines_string(benchmark::State &state)
{
    read_each_copy<lines_of_strings>(state, by_structs(many_lines()), structs_decode{});
}
void schema_decode_line_view(benchmark::State &state)
{
    read_each_copy<line_of_views>(state, by_schema(a_line()), schema_decode{});
}
void schema_decode_20_lines_view(benchmark::State &state)
{
    read_each_copy<lines_of_views>(state, by_schema(many_lines()), schema_decode{});
}
void schema_unverified_decode_20_lines_view(benchmark::State &state)
{
    read_each_copy<lines_of_views>(state, by_schema(many_lines()), schema_unverified_decode{});
}
void schema_decode_20_lines_string(benchmark::State &state)
{
    read_each_copy<lines_of_strings>(state, by_schema(many_lines()), schema_decode{});
}

BENCHMARK(structs_one_text_by_a_path_view);
BENCHMARK(structs_two_texts_by_paths_view);
BENCHMARK(structs_decode_line_view);
BENCHMARK(structs_decode_20_lines_view);
BENCHMARK(structs_decode_20_lines_string);
BENCHMARK(schema_decode_line_view);
BENCHMARK(schema_decode_20_lines_view);
BENCHMARK(schema_unverified_decode_20_lines_view);
BENCHMARK(schema_decode_20_lines_string);
BENCHMARK(memory_probe)->Name("memory_probe_after");

}

BENCHMARK_MAIN();
