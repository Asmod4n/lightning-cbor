// The bench of the access to a text through a view that knows whether its message is still there, against a
// std::string_view. CHECKED=1 adds the generation to the view: a pointer to the counter of the object and the
// number that the counter had when the view was made. Each access compares the two. CHECKED=2 also counts each
// access in memory. The class stands in this
// file only. Each row walks over 100 lines with three texts each; no row decodes.
#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct counters {
    std::uint64_t generation{1};
    std::uint64_t accesses{0};
};

#if defined(CHECKED)
[[noreturn, gnu::cold, gnu::noinline]] void throw_for_a_view_without_its_message()
{
    throw std::logic_error("bench: the message of a view is gone");
}

class text_view
{
    std::string_view text;
    counters *of_the_message;
    std::uint64_t number;

  public:
    text_view(std::string_view found, counters &given) noexcept
        : text{found}, of_the_message{&given}, number{given.generation}
    {
    }
    std::string_view get() const
    {
        if (of_the_message->generation != number) [[unlikely]]
            throw_for_a_view_without_its_message();
#if CHECKED == 2
        ++of_the_message->accesses;
#endif
        return text;
    }
    char operator[](std::size_t index) const { return get()[index]; }
    std::size_t size() const { return get().size(); }
};
#else
class text_view
{
    std::string_view text;

  public:
    text_view(std::string_view found, counters &) noexcept : text{found} {}
    std::string_view get() const { return text; }
    char operator[](std::size_t index) const { return text[index]; }
    std::size_t size() const { return text.size(); }
};
#endif

constexpr std::size_t count_of_lines = 100;
constexpr std::array<std::string_view, 3> texts_of_a_line{"a-user-of-the-machine", "2026-12-28T17:57:29Z",
                                                          "GET /pictures/of/the/house.png HTTP/1.1"};

struct message_with_views {
    std::string bytes;
    counters counted;
    std::vector<text_view> texts;
};

message_with_views make_the_message()
{
    message_with_views made;
    for (std::size_t line = 0; line != count_of_lines; ++line)
        for (const std::string_view text : texts_of_a_line)
            made.bytes += text;
    return made;
}

void fill_the_views(message_with_views &message)
{
    std::size_t at = 0;
    for (std::size_t line = 0; line != count_of_lines; ++line) {
        for (const std::string_view text : texts_of_a_line) {
            message.texts.emplace_back(std::string_view{message.bytes}.substr(at, text.size()), message.counted);
            at += text.size();
        }
    }
}

template <class Use> void walk_over_the_texts(benchmark::State &state, Use use)
{
    message_with_views message = make_the_message();
    fill_the_views(message);
    benchmark::DoNotOptimize(message);
    for (auto _ : state) {
        benchmark::ClobberMemory();
        std::uint64_t sum = 0;
        for (const text_view &text : message.texts)
            sum += use(text);
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(message.texts.size()));
}

void size_of_each_text(benchmark::State &state)
{
    walk_over_the_texts(state, [](const text_view &text) -> std::uint64_t { return text.size(); });
}
void compare_each_text(benchmark::State &state)
{
    std::string_view wanted = texts_of_a_line[1];
    benchmark::DoNotOptimize(wanted);
    walk_over_the_texts(state, [wanted](const text_view &text) -> std::uint64_t { return text.get() == wanted; });
}
void sum_of_the_characters_one_check_for_a_text(benchmark::State &state)
{
    walk_over_the_texts(state, [](const text_view &text) {
        std::uint64_t sum = 0;
        for (const char each : text.get())
            sum += static_cast<unsigned char>(each);
        return sum;
    });
}
void sum_of_the_characters_one_check_for_a_character(benchmark::State &state)
{
    walk_over_the_texts(state, [](const text_view &text) {
        std::uint64_t sum = 0;
        for (std::size_t index = 0; index != text.size(); ++index)
            sum += static_cast<unsigned char>(text[index]);
        return sum;
    });
}

BENCHMARK(size_of_each_text);
BENCHMARK(compare_each_text);
BENCHMARK(sum_of_the_characters_one_check_for_a_text);
BENCHMARK(sum_of_the_characters_one_check_for_a_character);

}

BENCHMARK_MAIN();
