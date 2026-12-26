// Stands in for Google Benchmark: runs the rows of a block of the bench unchanged. MODE=count collects the
// instructions of two passes under callgrind; MODE=time calls foreign code after each operation.
#pragma once
#include <valgrind/callgrind.h>
#include <x86intrin.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

extern "C" {
void foreign_0();
void foreign_4();
void foreign_8();
void foreign_12();
void foreign_16();
void foreign_24();
void foreign_48();
}

namespace benchmark
{
using IterationCount = std::int64_t;
inline void (*volatile foreign)() = foreign_0;
inline std::uint64_t operations = 0;
inline bool is_counted = false;
inline std::uint64_t begin_of_the_operation = 0;
inline std::vector<std::uint32_t> ticks(1 << 14);
template <class T> [[gnu::always_inline]] inline void DoNotOptimize(T &&value)
{
    asm volatile("" : : "m"(value) : "memory");
    if (is_counted) {
        ++operations;
        return;
    }
    unsigned processor = 0;
    const std::uint64_t end = __rdtscp(&processor);
    if (operations < ticks.size())
        ticks[operations] = static_cast<std::uint32_t>(end - begin_of_the_operation);
    ++operations;
    foreign();
    _mm_lfence();
    begin_of_the_operation = __rdtsc();
    _mm_lfence();
}
inline double least_ns = 1e6;
struct State {
    std::int64_t argument = 0;
    std::map<std::string, double> counters;
    double result = 0;
    std::int64_t range(int) const { return argument; }
    std::int64_t iterations() const { return 1; }
    void SetItemsProcessed(std::int64_t) {}
    struct [[gnu::unused]] nothing {
    };
    struct iterator {
        State *state;
        std::uint64_t pass = 0;
        std::chrono::steady_clock::time_point start;
        std::uint64_t first_operation = 0;
        nothing operator*() const { return {}; }
        [[gnu::noinline]] iterator &operator++()
        {
            ++pass;
            if (pass == 1) {
                if (is_counted)
                    CALLGRIND_TOGGLE_COLLECT;
                operations = 0;
                start = std::chrono::steady_clock::now();
            }
            return *this;
        }
        [[gnu::noinline]] bool operator!=(const iterator &)
        {
            if (pass < 2)
                return true;
            if (is_counted) {
                if (pass < 3)
                    return true;
                CALLGRIND_TOGGLE_COLLECT;
                state->result = static_cast<double>(operations - first_operation) / 2;
                return false;
            }
            const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
            if (ns < least_ns)
                return true;
            const auto last = ticks.begin() + static_cast<std::ptrdiff_t>(std::min<std::uint64_t>(operations, ticks.size()));
            const auto middle = ticks.begin() + (last - ticks.begin()) / 2;
            std::nth_element(ticks.begin(), middle, last);
            state->result = *middle;
            return false;
        }
    };
    iterator begin() { return {this, 0, {}, 0}; }
    iterator end() { return {this, 0, {}, 0}; }
};
struct row {
    std::string name;
    void (*function)(State &);
    std::vector<std::int64_t> arguments{};
    row *Name(const char *given)
    {
        name = given;
        return this;
    }
    row *Arg(std::int64_t given)
    {
        arguments.push_back(given);
        return this;
    }
};
inline std::vector<row *> &rows()
{
    static std::vector<row *> all;
    return all;
}
inline row *add(const char *name, void (*function)(State &))
{
    rows().push_back(new row{name, function});
    return rows().back();
}
inline void foreign_alone(State &state)
{
    int nothing = 0;
    for (auto _ : state)
        for (int i = 0; i < 100; ++i)
            DoNotOptimize(nothing);
}
inline int run()
{
    struct one {
        std::string name;
        void (*function)(State &);
        std::int64_t argument;
    };
    std::vector<one> all;
    for (const row *r : rows()) {
        if (r->name.starts_with("memory_probe"))
            continue;
        if (r->arguments.empty())
            all.push_back({r->name, r->function, 0});
        for (const std::int64_t a : r->arguments)
            all.push_back({r->name + "/" + std::to_string(a), r->function, a});
    }
    if (std::strcmp(std::getenv("MODE"), "count") == 0) {
        is_counted = true;
        for (const one &r : all) {
            State s{r.argument, {}, 0};
            r.function(s);
            CALLGRIND_DUMP_STATS_AT(r.name.c_str());
            std::fprintf(stdout, "%s %g\n", r.name.c_str(), s.result);
        }
        return 0;
    }
    // "4" and "4again" are the same code: their difference is the noise.
    const std::vector<std::pair<const char *, void (*)()>> sizes{
        {"4", foreign_4},   {"4again", foreign_4}, {"8", foreign_8},  {"12", foreign_12},
        {"16", foreign_16}, {"24", foreign_24},    {"48", foreign_48}};
    all.push_back({"foreign_alone", foreign_alone, 0});
    const int repetitions = std::atoi(std::getenv("REPETITIONS"));
    for (int n = 0; n < repetitions; ++n)
        for (std::size_t r = 0; r < all.size(); ++r)
            for (std::size_t i = 0; i < sizes.size(); ++i) {
                const auto &[size, function] = sizes[(i + static_cast<std::size_t>(n) + r) % sizes.size()];
                foreign = function;
                State s{all[r].argument, {}, 0};
                all[r].function(s);
                std::fprintf(stdout, "%s %s %.2f\n", all[r].name.c_str(), size, s.result);
            }
    return 0;
}
}
#define L1I_JOIN2(a, b) a##b
#define L1I_JOIN(a, b) L1I_JOIN2(a, b)
#define BENCHMARK(...)                                                                                                 \
    [[gnu::unused]] static benchmark::row *L1I_JOIN(row_, __COUNTER__) = benchmark::add(#__VA_ARGS__, __VA_ARGS__)
#define BENCHMARK_MAIN()                                                                                               \
    int main() { return benchmark::run(); }
