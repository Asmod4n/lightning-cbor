// The bench of a value that stands in one object with the message that its views point into, against a read of
// views from a message that stays outside. OWNING=0 reads as the library does today. OWNING=1 reads messages
// that already lie in their objects. OWNING=2 makes one object for each message: the message moves in, is read
// and moves out again. OWNING=3 uses one object for all messages, and each message moves in and out again.
// With FILL each arm copies the bytes of a message into one buffer that keeps its storage, as a read from a
// socket fills it: OWNING=0 into a buffer beside the value, each other number into the buffer of the object.
// The class stands in this file only; the library has no such class.
#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if !defined(OWNING)
#define OWNING 0
#endif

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

#if OWNING != 0
inline void clear_and_keep_the_storage(log_line<std::string_view> &value) noexcept { value = {}; }
inline void clear_and_keep_the_storage(log_lines<std::string_view> &value) noexcept { value.lines.clear(); }
#endif

template <class T> class owning
{
    message bytes;
    T value{};

  public:
    explicit owning(message &&encoded) noexcept : bytes{std::move(encoded)} {}
    owning(const owning &) = delete;
    owning &operator=(const owning &) = delete;
    owning(owning &&from) noexcept : bytes{std::move(from.bytes)}, value{std::exchange(from.value, T{})} {}
    owning &operator=(owning &&from) noexcept
    {
        value = T{};
        bytes = std::move(from.bytes);
        value = std::exchange(from.value, T{});
        return *this;
    }
    ~owning() = default;
    const T &operator*() const & noexcept { return value; }
    void operator*() const && = delete;
    const T *operator->() const & noexcept { return std::addressof(value); }
    void operator->() const && = delete;
    message base() &&
    {
        value = T{};
        return std::move(bytes);
    }
    void clear() noexcept
    {
        clear_and_keep_the_storage(value);
        bytes.clear();
    }
    void replace(message &&encoded) noexcept
    {
        clear_and_keep_the_storage(value);
        bytes = std::move(encoded);
    }
    message extract() noexcept
    {
        clear_and_keep_the_storage(value);
        return std::move(bytes);
    }
    void assign(std::span<const std::byte> encoded)
    {
        clear_and_keep_the_storage(value);
        bytes.assign(encoded.begin(), encoded.end());
    }
    template <class Read> cbor::decode_result read_by(Read read)
    {
        return read(std::span<const std::byte>{bytes}, value);
    }
};

constexpr std::size_t count_of_lines = 20;

log_line<std::string> a_line()
{
    return {3232235777U, "a-user-of-the-machine", "2026-12-28T17:57:29Z", "GET /pictures/of/the/house.png HTTP/1.1", 200, 48213};
}
log_lines<std::string> many_lines(std::size_t count = count_of_lines)
{
    return {std::vector<log_line<std::string>>(count, a_line())};
}

std::vector<message> copies_in_the_cold_bytes(const message &one)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return std::vector<message>(static_cast<std::size_t>(std::stoull(std::string{given})) / one.size(), one);
}

void check(const cbor::decode_result &result)
{
    if (!result) [[unlikely]]
        throw std::logic_error("bench: a message was refused");
}

template <class T, class Read> void read_each_copy(benchmark::State &state, const message &one, Read read)
{
    std::vector<message> all = copies_in_the_cold_bytes(one);
#if defined(FILL) && OWNING == 0
    message buffer;
    T to{};
    for (auto _ : state) {
        for (const message &from : all) {
            buffer.assign(from.begin(), from.end());
            const cbor::decode_result result = read(std::span<const std::byte>{buffer}, to);
            check(result);
            benchmark::DoNotOptimize(to);
        }
    }
#elif defined(FILL)
    owning<T> object{message{}};
    for (auto _ : state) {
        for (const message &from : all) {
            object.assign(from);
            const cbor::decode_result result = object.read_by(read);
            check(result);
            benchmark::DoNotOptimize(object);
        }
    }
#elif OWNING == 3
    owning<T> object{message{}};
    for (auto _ : state) {
        for (message &from : all) {
            object.replace(std::move(from));
            const cbor::decode_result result = object.read_by(read);
            check(result);
            benchmark::DoNotOptimize(object);
            from = object.extract();
        }
    }
#elif OWNING == 0
    T to{};
    for (auto _ : state) {
        for (const message &from : all) {
            const cbor::decode_result result = read(std::span<const std::byte>{from}, to);
            check(result);
            benchmark::DoNotOptimize(to);
        }
    }
#elif OWNING == 1
    std::vector<owning<T>> objects;
    objects.reserve(all.size());
    for (message &from : all)
        objects.emplace_back(std::move(from));
    for (auto _ : state) {
        for (owning<T> &object : objects) {
            const cbor::decode_result result = object.read_by(read);
            check(result);
            benchmark::DoNotOptimize(object);
        }
    }
#else
    for (auto _ : state) {
        for (message &from : all) {
            owning<T> object{std::move(from)};
            const cbor::decode_result result = object.read_by(read);
            check(result);
            benchmark::DoNotOptimize(object);
            from = std::move(object).base();
        }
    }
#endif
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

constexpr auto structs_read = [](std::span<const std::byte> from, auto &to) { return cbor::structs::decode(from, to); };
constexpr auto schema_read = [](std::span<const std::byte> from, auto &to) { return cbor::schema::decode(from, to); };

using line_of_views = log_line<std::string_view>;
using lines_of_views = log_lines<std::string_view>;

void structs_line(benchmark::State &state) { read_each_copy<line_of_views>(state, by_structs(a_line()), structs_read); }
void structs_20_lines(benchmark::State &state) { read_each_copy<lines_of_views>(state, by_structs(many_lines()), structs_read); }
void schema_line(benchmark::State &state) { read_each_copy<line_of_views>(state, by_schema(a_line()), schema_read); }
void schema_20_lines(benchmark::State &state) { read_each_copy<lines_of_views>(state, by_schema(many_lines()), schema_read); }
void structs_100_lines(benchmark::State &state) { read_each_copy<lines_of_views>(state, by_structs(many_lines(100)), structs_read); }
void schema_100_lines(benchmark::State &state) { read_each_copy<lines_of_views>(state, by_schema(many_lines(100)), schema_read); }

BENCHMARK(structs_100_lines);
BENCHMARK(schema_100_lines);
BENCHMARK(structs_line);
BENCHMARK(structs_20_lines);
BENCHMARK(schema_line);
BENCHMARK(schema_20_lines);

}

BENCHMARK_MAIN();
