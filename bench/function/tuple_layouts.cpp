// A hypothesis for std::pair and std::tuple in cbor::schema: two ways to lay out five elements, of which two
// are texts, and what each costs to read. The elements: uint32 id, text name, uint16 kind, text note, double
// price.
// as_a_struct: the layout that a struct has today: the three fixed elements, a table of two offsets, the two
//   texts. The rows use the public calls on a struct with these five members.
// in_order: the five elements as five items in the order of their declaration, with no table. The rows read
//   them one after the other with the reads of the library for each kind of item, which is what a build of
//   this layout would do.
// _decode reads every element and checks each head; _unverified_decode checks only the bounds. _last_text reads
// only the note: as_a_struct through its entry in the table, in_order past the items before it.
// Each row reads the same count of messages, which lie one after the other in one buffer of about COLD_BYTES
// bytes. The rows of one binary
// are compared with each other; commit a and commit b are the same commit.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace tuple_layouts
{

struct record {
    std::uint32_t id;
    std::string name;
    std::uint16_t kind;
    std::string note;
    double price;
    bool operator==(const record &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(tuple_layouts::record, 2001);

namespace
{

using cbor::detail::cursor;
using cbor::detail::major_type;
using tuple_layouts::record;

constexpr std::size_t count_of_elements = 5;
constexpr std::uint32_t step_of_the_id = 7919;
constexpr std::uint16_t kinds = 9;

record the_record(std::uint32_t i)
{
    return {i * step_of_the_id, "name " + std::to_string(i % 1000), static_cast<std::uint16_t>(i % kinds),
            "a note of some length", 1.5 + i};
}

// The count of messages that fills COLD_BYTES in the layout in order; both layouts hold this count, so every
// row reads the same records.
constexpr std::size_t bytes_of_a_message_in_order = 60;
std::size_t count_of_messages()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / bytes_of_a_message_in_order;
}

void append_in_order(std::vector<std::byte> &to, const record &value)
{
    cbor::detail::growing_sink<std::byte, std::allocator<std::byte>> sink{to};
    sink.put(cbor::detail::head_in_shortest_form(major_type::array, count_of_elements).used());
    cbor::detail::put_schema(sink, value.id);
    cbor::detail::put_schema(sink, value.name);
    cbor::detail::put_schema(sink, value.kind);
    cbor::detail::put_schema(sink, value.note);
    cbor::detail::put_schema(sink, value.price);
}

template <class Append> std::vector<std::byte> a_buffer_of_messages(Append append)
{
    std::vector<std::byte> all;
    const std::size_t count = count_of_messages();
    for (std::uint32_t i = 0; i < count; ++i)
        append(all, the_record(i));
    return all;
}

const std::vector<std::byte> &messages_as_a_struct()
{
    static const std::vector<std::byte> made =
        a_buffer_of_messages([](std::vector<std::byte> &to, const record &value) { cbor::schema::encode(to, value); });
    return made;
}
const std::vector<std::byte> &messages_in_order()
{
    static const std::vector<std::byte> made = a_buffer_of_messages(append_in_order);
    return made;
}

// Reads the head of the array of five; gives the cursor after it, or a null cursor.
template <bool types_are_checked> cursor<std::byte> after_the_head_of_the_array(std::span<const std::byte> from)
{
    cbor::detail::front_and_rest<std::byte> head =
        cbor::detail::split_at(cbor::detail::start_at(from), cbor::detail::rfc8949::size_of_initial_byte);
    if (!head.rest) [[unlikely]]
        return {};
    if constexpr (types_are_checked) {
        const std::byte expected = cbor::detail::head_in_shortest_form(major_type::array, count_of_elements).bytes.front();
        if (head.front.front() != expected) [[unlikely]]
            return {};
    }
    return std::move(head.rest);
}

template <bool types_are_checked> std::size_t read_in_order(std::span<const std::byte> from, record &value)
{
    cbor::detail::no_report quiet;
    cursor<std::byte> at = after_the_head_of_the_array<types_are_checked>(from);
    at = cbor::detail::read_schema<types_are_checked>(std::move(at), value.id, from, quiet);
    at = cbor::detail::read_schema<types_are_checked>(std::move(at), value.name, from, quiet);
    at = cbor::detail::read_schema<types_are_checked>(std::move(at), value.kind, from, quiet);
    at = cbor::detail::read_schema<types_are_checked>(std::move(at), value.note, from, quiet);
    at = cbor::detail::read_schema<types_are_checked>(std::move(at), value.price, from, quiet);
    if (!at) [[unlikely]]
        throw std::logic_error("bench: a message was refused");
    return from.size() - at.remaining();
}

// Reads the note and gives the size of the whole message, which the texts and the fixed sizes give.
std::size_t read_the_last_text_in_order(std::span<const std::byte> from, std::string_view &note)
{
    cbor::detail::no_report quiet;
    cursor<std::byte> at = after_the_head_of_the_array<true>(from);
    at = cbor::detail::split_at(std::move(at), cbor::detail::encoded_size_of<std::uint32_t>()).rest;
    std::string_view name;
    at = cbor::detail::read_schema<true>(std::move(at), name, from, quiet);
    at = cbor::detail::split_at(std::move(at), cbor::detail::encoded_size_of<std::uint16_t>()).rest;
    at = cbor::detail::read_schema<true>(std::move(at), note, from, quiet);
    at = cbor::detail::split_at(std::move(at), cbor::detail::encoded_size_of<double>()).rest;
    if (!at) [[unlikely]]
        throw std::logic_error("bench: a message was refused");
    return from.size() - at.remaining();
}

template <class Read> void read_each_message(benchmark::State &state, const std::vector<std::byte> &all, Read read)
{
    record value{};
    std::size_t count = 0;
    for (auto _ : state) {
        std::span<const std::byte> rest{all};
        count = 0;
        while (!rest.empty()) {
            rest = rest.subspan(read(rest, value));
            benchmark::DoNotOptimize(value);
            ++count;
        }
    }
    if (value != the_record(static_cast<std::uint32_t>(count - 1)))
        throw std::logic_error("bench: the last record is not the one that was written");
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(count));
    state.counters["bytes_of_a_message"] = static_cast<double>(all.size()) / static_cast<double>(count);
}

void as_a_struct_decode(benchmark::State &state)
{
    read_each_message(state, messages_as_a_struct(), [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::decode(from, to);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: a message was refused");
        return r.offset;
    });
}
void as_a_struct_unverified_decode(benchmark::State &state)
{
    read_each_message(state, messages_as_a_struct(), [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        if (!r) [[unlikely]]
            throw std::logic_error("bench: a message was refused");
        return r.offset;
    });
}
void in_order_decode(benchmark::State &state)
{
    read_each_message(state, messages_in_order(),
                      [](std::span<const std::byte> from, record &to) { return read_in_order<true>(from, to); });
}
void in_order_unverified_decode(benchmark::State &state)
{
    read_each_message(state, messages_in_order(),
                      [](std::span<const std::byte> from, record &to) { return read_in_order<false>(from, to); });
}

// Both rows take the size of a message from the place and the length of the note, which is its last text; the
// struct layout holds the double before the texts, the layout in order holds it after them.
void as_a_struct_last_text(benchmark::State &state)
{
    const std::vector<std::byte> &all = messages_as_a_struct();
    for (auto _ : state) {
        std::size_t sum = 0;
        std::span<const std::byte> rest{all};
        while (!rest.empty()) {
            std::string_view note;
            auto r = cbor::schema::at_path<record, "$.note">(rest, note);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            sum += note.size();
            rest = rest.subspan(r.offset + cbor::detail::size_of_an_offset + note.size());
        }
        benchmark::DoNotOptimize(sum);
    }
}
void in_order_last_text(benchmark::State &state)
{
    const std::vector<std::byte> &all = messages_in_order();
    for (auto _ : state) {
        std::size_t sum = 0;
        std::span<const std::byte> rest{all};
        while (!rest.empty()) {
            std::string_view note;
            rest = rest.subspan(read_the_last_text_in_order(rest, note));
            sum += note.size();
        }
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(as_a_struct_decode);
BENCHMARK(in_order_decode);
BENCHMARK(as_a_struct_unverified_decode);
BENCHMARK(in_order_unverified_decode);
BENCHMARK(as_a_struct_last_text);
BENCHMARK(in_order_last_text);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
