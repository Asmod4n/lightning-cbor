// The bench of cbor::schema against FlatBuffers 23.5.26 for the same record: uint32 id, double price, bool ok,
// uint32 count, uint16 kind, int64 stamp. Each record is a message of its own, and each row reads the same count
// of records, one after the other, into one native struct.
// schema_decode: cbor::schema::decode, which checks the head of each member and the range of each signed number.
// schema_unverified_decode: cbor::schema::unverified_decode, which checks only that the record lies inside the input.
// flatbuffers_table_verified: the record as a table, read after its Verifier accepted the message.
// flatbuffers_table: the same with no Verifier, which FlatBuffers allows only for input that is trusted; it
//   makes no bounds check at all.
// flatbuffers_struct_verified and flatbuffers_struct: the record as a struct inside a table, the form of
//   FlatBuffers with fixed places.
// flatbuffers_vector_of_structs: one message holds 1000 records as a vector of structs, the form in which
//   FlatBuffers reads with no step for each record; no Verifier. The row reads the same count of records.
// flatbuffers_vector_one_field and schema_trusted_one_field_of_each: only the count of each record is read and
//   added; the row of cbor::schema decodes the record and takes the member.
// schema_one_field_by_path and schema_unverified_one_field_by_path: the count of each record through at_path.
// schema_vector_walk and schema_vector_unverified_walk: one message of cbor::schema holds 1000 records, and a
//   path with a wildcard gives each record to a function; the two rows with one_field give only the count.
// flatbuffers_vector_of_structs_verified: the vector of structs after its Verifier accepted the message.
// The header of the FlatBuffers record is made by flatc from bench/function/record.fbs into bench/generated/.
// g++ reports a possible null pointer in a function of the FlatBuffers header where that function is inlined
// into this file, and the bench builds with that warning as an error.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wnull-dereference"
#endif
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <glaze/cbor.hpp>
#include <record_generated.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

struct record {
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
};

}
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);
namespace
{

constexpr std::uint32_t step_of_the_id = 7919;
constexpr std::uint16_t kinds = 9;
constexpr std::size_t alignment_of_a_message = 8;

record the_record(std::uint32_t i)
{
    return {i * step_of_the_id, 1.5 + i, i % 2 == 0, i, static_cast<std::uint16_t>(i % kinds), -std::int64_t{i}};
}

// The count of records that fills COLD_BYTES in cbor::schema; every row reads this count.
std::size_t records()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    std::vector<std::byte> one;
    cbor::schema::encode(one, record{});
    const std::size_t fit = static_cast<std::size_t>(std::stoull(std::string{given})) / one.size();
    // A whole count of vectors of 1000 records, so that every row reads the same records.
    return fit / 1000 * 1000;
}

template <class Byte> struct input {
    std::vector<Byte> bytes;
    std::size_t size_of_a_message = 0;
};

}
template <class Byte> struct cbor::describe_members<input<Byte>> {
    static constexpr std::uint64_t tag_number{2002};
};
namespace
{

const input<std::byte> &schema_input()
{
    static const input<std::byte> made = [] {
        input<std::byte> in;
        for (std::size_t i = 0; i < records(); ++i)
            cbor::schema::encode(in.bytes, the_record(static_cast<std::uint32_t>(i)));
        in.size_of_a_message = in.bytes.size() / records();
        return in;
    }();
    return made;
}

template <class Build> input<std::uint8_t> flatbuffers_input(Build build)
{
    input<std::uint8_t> in;
    for (std::size_t i = 0; i < records(); ++i) {
        flatbuffers::FlatBufferBuilder builder;
        builder.ForceDefaults(true);
        build(builder, the_record(static_cast<std::uint32_t>(i)));
        const auto message = builder.GetBufferSpan();
        if (in.size_of_a_message == 0)
            in.size_of_a_message = message.size();
        if (message.size() != in.size_of_a_message || message.size() % alignment_of_a_message != 0)
            throw std::logic_error("bench: the messages of FlatBuffers do not have one aligned size");
        in.bytes.insert(in.bytes.end(), message.begin(), message.end());
    }
    return in;
}

const input<std::uint8_t> &table_input()
{
    static const input<std::uint8_t> made = flatbuffers_input([](flatbuffers::FlatBufferBuilder &builder, const record &r) {
        builder.Finish(bench_of_flatbuffers::CreateRecordTable(builder, r.id, r.price, r.ok, r.count, r.kind, r.stamp));
    });
    return made;
}

const input<std::uint8_t> &struct_input()
{
    static const input<std::uint8_t> made = flatbuffers_input([](flatbuffers::FlatBufferBuilder &builder, const record &r) {
        const bench_of_flatbuffers::RecordStruct in_a_struct{r.price, r.stamp, r.id, r.count, r.kind, r.ok};
        builder.Finish(bench_of_flatbuffers::CreateRecordInAStruct(builder, &in_a_struct));
    });
    return made;
}

template <class Byte, class Read> void read_each_record(benchmark::State &state, const input<Byte> &in, Read read)
{
    record value{};
    const std::size_t count = in.bytes.size() / in.size_of_a_message;
    for (auto _ : state) {
        std::span<const Byte> rest{in.bytes};
        for (std::size_t i = 0; i < count; ++i) {
            if (!read(rest.first(in.size_of_a_message), value)) [[unlikely]]
                throw std::logic_error("bench: a record was refused");
            benchmark::DoNotOptimize(value);
            rest = rest.subspan(in.size_of_a_message);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(count));
    state.counters["bytes_of_a_record"] = static_cast<double>(in.size_of_a_message);
}

void take(const bench_of_flatbuffers::RecordTable &from, record &to)
{
    to = {from.id(), from.price(), from.ok(), from.count(), from.kind(), from.stamp()};
}
void take(const bench_of_flatbuffers::RecordStruct &from, record &to)
{
    to = {from.id(), from.price(), from.ok(), from.count(), from.kind(), from.stamp()};
}

constexpr std::size_t records_of_a_vector = 1000;

const input<std::uint8_t> &vector_input()
{
    static const input<std::uint8_t> made = [] {
        input<std::uint8_t> in;
        for (std::size_t first = 0; first < records(); first += records_of_a_vector) {
            flatbuffers::FlatBufferBuilder builder;
            std::vector<bench_of_flatbuffers::RecordStruct> rows;
            for (std::size_t i = first; i < first + records_of_a_vector; ++i) {
                const record r = the_record(static_cast<std::uint32_t>(i));
                rows.emplace_back(r.price, r.stamp, r.id, r.count, r.kind, r.ok);
            }
            builder.Finish(bench_of_flatbuffers::CreateRecords(builder, builder.CreateVectorOfStructs(rows)));
            const auto message = builder.GetBufferSpan();
            if (in.size_of_a_message == 0)
                in.size_of_a_message = message.size();
            if (message.size() != in.size_of_a_message || message.size() % alignment_of_a_message != 0)
                throw std::logic_error("bench: the messages of FlatBuffers do not have one aligned size");
            in.bytes.insert(in.bytes.end(), message.begin(), message.end());
        }
        return in;
    }();
    return made;
}

void flatbuffers_vector_of_structs(benchmark::State &state)
{
    const input<std::uint8_t> &in = vector_input();
    record value{};
    for (auto _ : state) {
        std::span<const std::uint8_t> rest{in.bytes};
        while (!rest.empty()) {
            const auto *rows = flatbuffers::GetRoot<bench_of_flatbuffers::Records>(rest.data())->records();
            for (const bench_of_flatbuffers::RecordStruct *row : *rows) {
                take(*row, value);
                benchmark::DoNotOptimize(value);
            }
            rest = rest.subspan(in.size_of_a_message);
        }
    }
    state.counters["bytes_of_a_record"] = static_cast<double>(in.size_of_a_message) / records_of_a_vector;
}

void flatbuffers_vector_one_field(benchmark::State &state)
{
    const input<std::uint8_t> &in = vector_input();
    for (auto _ : state) {
        std::uint64_t sum = 0;
        std::span<const std::uint8_t> rest{in.bytes};
        while (!rest.empty()) {
            const auto *rows = flatbuffers::GetRoot<bench_of_flatbuffers::Records>(rest.data())->records();
            for (const bench_of_flatbuffers::RecordStruct *row : *rows)
                sum += row->count();
            rest = rest.subspan(in.size_of_a_message);
        }
        benchmark::DoNotOptimize(sum);
    }
}

void schema_trusted_one_field_of_each(benchmark::State &state)
{
    const input<std::byte> &in = schema_input();
    for (auto _ : state) {
        std::uint64_t sum = 0;
        std::span<const std::byte> rest{in.bytes};
        while (!rest.empty()) {
            record value{};
            auto r = cbor::schema::unverified_decode(rest, value);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record was refused");
            sum += value.count;
            rest = rest.subspan(r.offset);
        }
        benchmark::DoNotOptimize(sum);
    }
}

// One member of each record, read through its path with no decode of the record.
template <class Read> void read_one_member_of_each_record(benchmark::State &state, Read read)
{
    const input<std::byte> &in = schema_input();
    for (auto _ : state) {
        std::uint64_t sum = 0;
        std::span<const std::byte> rest{in.bytes};
        while (!rest.empty()) {
            std::uint32_t count = 0;
            if (!read(rest.first(in.size_of_a_message), count)) [[unlikely]]
                throw std::logic_error("bench: a record was refused");
            sum += count;
            rest = rest.subspan(in.size_of_a_message);
        }
        benchmark::DoNotOptimize(sum);
    }
}
void schema_one_field_by_path(benchmark::State &state)
{
    read_one_member_of_each_record(state, [](std::span<const std::byte> from, std::uint32_t &count) {
        auto r = cbor::schema::at_path<record, "$.count">(from, count);
        return static_cast<bool>(r);
    });
}
void schema_unverified_one_field_by_path(benchmark::State &state)
{
    read_one_member_of_each_record(state, [](std::span<const std::byte> from, std::uint32_t &count) {
        auto r = cbor::schema::unverified_at_path<record, "$.count">(from, count);
        return static_cast<bool>(r);
    });
}

// The form of cbor::schema that matches the vector of structs: one message holds 1000 records.
struct records_in_one_message {
    std::vector<record> records;
};

}
CBOR_DEFINE_TYPE_MEMBERS(records_in_one_message, 2003);
namespace
{

const input<std::byte> &schema_vector_input()
{
    static const input<std::byte> made = [] {
        input<std::byte> in;
        for (std::size_t first = 0; first < records(); first += records_of_a_vector) {
            records_in_one_message message;
            for (std::size_t i = first; i < first + records_of_a_vector; ++i)
                message.records.push_back(the_record(static_cast<std::uint32_t>(i)));
            const std::size_t size_before = in.bytes.size();
            cbor::schema::encode(in.bytes, message);
            if (in.size_of_a_message == 0)
                in.size_of_a_message = in.bytes.size() - size_before;
            if (in.bytes.size() - size_before != in.size_of_a_message)
                throw std::logic_error("bench: the messages of cbor::schema do not have one size");
        }
        return in;
    }();
    return made;
}

template <class Walk> void walk_each_message(benchmark::State &state, Walk walk)
{
    const input<std::byte> &in = schema_vector_input();
    for (auto _ : state) {
        std::span<const std::byte> rest{in.bytes};
        while (!rest.empty()) {
            if (!walk(rest.first(in.size_of_a_message))) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            rest = rest.subspan(in.size_of_a_message);
        }
    }
    state.counters["bytes_of_a_record"] = static_cast<double>(in.size_of_a_message) / records_of_a_vector;
}
void schema_vector_walk(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        auto r = cbor::schema::at_path<records_in_one_message, "$.records[*]">(message, [](const record &row) {
            record value = row;
            benchmark::DoNotOptimize(value);
        });
        return static_cast<bool>(r);
    });
}
void schema_vector_unverified_walk(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        auto r = cbor::schema::unverified_at_path<records_in_one_message, "$.records[*]">(message, [](const record &row) {
            record value = row;
            benchmark::DoNotOptimize(value);
        });
        return static_cast<bool>(r);
    });
}
// The same walk, and the function of the caller takes the record as a value.
void schema_vector_unverified_walk_by_value(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        auto r = cbor::schema::unverified_at_path<records_in_one_message, "$.records[*]">(message, [](record row) {
            benchmark::DoNotOptimize(row);
        });
        return static_cast<bool>(r);
    });
}
void schema_vector_walk_by_value(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        auto r = cbor::schema::at_path<records_in_one_message, "$.records[*]">(message, [](record row) {
            benchmark::DoNotOptimize(row);
        });
        return static_cast<bool>(r);
    });
}
// The same walk, and the function of the caller makes no copy of the record that it is given.
void schema_vector_unverified_walk_with_no_copy(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        auto r = cbor::schema::unverified_at_path<records_in_one_message, "$.records[*]">(
            message, [](const record &row) {
                const record *given = &row;
                benchmark::DoNotOptimize(given);
            });
        return static_cast<bool>(r);
    });
}
// The same walk, and the function of the caller takes each member, as the rows of FlatBuffers do.
void schema_vector_unverified_walk_member_by_member(benchmark::State &state)
{
    record value{};
    walk_each_message(state, [&](std::span<const std::byte> message) {
        auto r = cbor::schema::unverified_at_path<records_in_one_message, "$.records[*]">(message, [&](const record &row) {
            value.id = row.id;
            value.price = row.price;
            value.ok = row.ok;
            value.count = row.count;
            value.kind = row.kind;
            value.stamp = row.stamp;
            benchmark::DoNotOptimize(value);
        });
        return static_cast<bool>(r);
    });
}
void schema_vector_walk_one_field(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        std::uint64_t sum = 0;
        auto r = cbor::schema::at_path<records_in_one_message, "$.records[*].count">(message, [&](std::uint32_t count) { sum += count; });
        benchmark::DoNotOptimize(sum);
        return static_cast<bool>(r);
    });
}
void schema_vector_unverified_walk_one_field(benchmark::State &state)
{
    walk_each_message(state, [](std::span<const std::byte> message) {
        std::uint64_t sum = 0;
        auto r = cbor::schema::unverified_at_path<records_in_one_message, "$.records[*].count">(message, [&](std::uint32_t count) { sum += count; });
        benchmark::DoNotOptimize(sum);
        return static_cast<bool>(r);
    });
}

// The vector of structs after its Verifier accepted the message.
void flatbuffers_vector_of_structs_verified(benchmark::State &state)
{
    const input<std::uint8_t> &in = vector_input();
    record value{};
    for (auto _ : state) {
        std::span<const std::uint8_t> rest{in.bytes};
        while (!rest.empty()) {
            flatbuffers::Verifier verifier{rest.data(), in.size_of_a_message};
            if (!verifier.VerifyBuffer<bench_of_flatbuffers::Records>(nullptr)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            const auto *rows = flatbuffers::GetRoot<bench_of_flatbuffers::Records>(rest.data())->records();
            for (const bench_of_flatbuffers::RecordStruct *row : *rows) {
                take(*row, value);
                benchmark::DoNotOptimize(value);
            }
            rest = rest.subspan(in.size_of_a_message);
        }
    }
}

void schema_decode(benchmark::State &state)
{
    read_each_record(state, schema_input(), [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::decode(from, to);
        return static_cast<bool>(r);
    });
}
void schema_unverified_decode(benchmark::State &state)
{
    read_each_record(state, schema_input(), [](std::span<const std::byte> from, record &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(r);
    });
}
void flatbuffers_table_verified(benchmark::State &state)
{
    read_each_record(state, table_input(), [](std::span<const std::uint8_t> from, record &to) {
        flatbuffers::Verifier verifier{from.data(), from.size()};
        if (!verifier.VerifyBuffer<bench_of_flatbuffers::RecordTable>(nullptr))
            return false;
        take(*flatbuffers::GetRoot<bench_of_flatbuffers::RecordTable>(from.data()), to);
        return true;
    });
}
void flatbuffers_table(benchmark::State &state)
{
    read_each_record(state, table_input(), [](std::span<const std::uint8_t> from, record &to) {
        take(*flatbuffers::GetRoot<bench_of_flatbuffers::RecordTable>(from.data()), to);
        return true;
    });
}
void flatbuffers_struct_verified(benchmark::State &state)
{
    read_each_record(state, struct_input(), [](std::span<const std::uint8_t> from, record &to) {
        flatbuffers::Verifier verifier{from.data(), from.size()};
        if (!verifier.VerifyBuffer<bench_of_flatbuffers::RecordInAStruct>(nullptr))
            return false;
        take(*flatbuffers::GetRoot<bench_of_flatbuffers::RecordInAStruct>(from.data())->record(), to);
        return true;
    });
}
void flatbuffers_struct(benchmark::State &state)
{
    read_each_record(state, struct_input(), [](std::span<const std::uint8_t> from, record &to) {
        take(*flatbuffers::GetRoot<bench_of_flatbuffers::RecordInAStruct>(from.data())->record(), to);
        return true;
    });
}

// The writes. Each row writes the same records, from the native form of its library, into memory that it uses again.
const std::vector<record> &the_records()
{
    static const std::vector<record> made = [] {
        std::vector<record> all;
        for (std::size_t i = 0; i < records(); ++i)
            all.push_back(the_record(static_cast<std::uint32_t>(i)));
        return all;
    }();
    return made;
}

void schema_encode_into_a_span(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    std::array<std::byte, 64> destination{};
    for (auto _ : state) {
        for (const record &one : all) {
            auto r = cbor::schema::encode(std::span{destination}, one);
            if (!r) [[unlikely]]
                throw std::logic_error("bench: a record was not written");
            benchmark::DoNotOptimize(destination);
        }
    }
}
void schema_encode_into_a_vector(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    std::vector<std::byte> destination;
    for (auto _ : state) {
        for (const record &one : all) {
            destination.clear();
            cbor::schema::encode(destination, one);
            benchmark::DoNotOptimize(destination.data());
        }
    }
}
void flatbuffers_table_build(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    flatbuffers::FlatBufferBuilder builder;
    builder.ForceDefaults(true);
    for (auto _ : state) {
        for (const record &r : all) {
            builder.Clear();
            builder.Finish(bench_of_flatbuffers::CreateRecordTable(builder, r.id, r.price, r.ok, r.count, r.kind, r.stamp));
            benchmark::DoNotOptimize(builder.GetBufferPointer());
        }
    }
}
void flatbuffers_struct_build(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    flatbuffers::FlatBufferBuilder builder;
    builder.ForceDefaults(true);
    for (auto _ : state) {
        for (const record &r : all) {
            builder.Clear();
            const bench_of_flatbuffers::RecordStruct in_a_struct{r.price, r.stamp, r.id, r.count, r.kind, r.ok};
            builder.Finish(bench_of_flatbuffers::CreateRecordInAStruct(builder, &in_a_struct));
            benchmark::DoNotOptimize(builder.GetBufferPointer());
        }
    }
}
// 1000 records in one message. cbor::schema writes them from a std::vector of the record; FlatBuffers writes
// them from a std::vector of its own struct, which already has the layout of the wire.
void schema_encode_a_vector_of_records(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    std::vector<records_in_one_message> messages;
    for (std::size_t first = 0; first < all.size(); first += records_of_a_vector)
        messages.push_back({{all.begin() + static_cast<std::ptrdiff_t>(first),
                             all.begin() + static_cast<std::ptrdiff_t>(first + records_of_a_vector)}});
    std::vector<std::byte> destination;
    for (auto _ : state) {
        for (const records_in_one_message &message : messages) {
            destination.clear();
            cbor::schema::encode(destination, message);
            benchmark::DoNotOptimize(destination.data());
        }
    }
}
void flatbuffers_vector_of_structs_build(benchmark::State &state)
{
    const std::vector<record> &all = the_records();
    std::vector<std::vector<bench_of_flatbuffers::RecordStruct>> messages;
    for (std::size_t first = 0; first < all.size(); first += records_of_a_vector) {
        std::vector<bench_of_flatbuffers::RecordStruct> rows;
        for (std::size_t i = first; i < first + records_of_a_vector; ++i) {
            const record &r = all[i];
            rows.emplace_back(r.price, r.stamp, r.id, r.count, r.kind, r.ok);
        }
        messages.push_back(std::move(rows));
    }
    flatbuffers::FlatBufferBuilder builder;
    for (auto _ : state) {
        for (const std::vector<bench_of_flatbuffers::RecordStruct> &rows : messages) {
            builder.Clear();
            builder.Finish(bench_of_flatbuffers::CreateRecords(builder, builder.CreateVectorOfStructs(rows)));
            benchmark::DoNotOptimize(builder.GetBufferPointer());
        }
    }
}
}

// Glaze reads the names of the members of a type with external linkage, so the record of this bench stands here
// once more, outside the unnamed namespace, with the same members in the same order.
namespace record_of_the_plain_cbor
{
struct record {
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::int64_t stamp;
};
}

namespace
{

// The same 1000 records in one message as plain CBOR: an array of maps with the names of the members as keys and
// each number in its shortest form. cbor::structs writes it, and glz::write_cbor of Glaze v9.1.0 writes the same
// data item from the same std::vector.
using plain_record = record_of_the_plain_cbor::record;
std::vector<std::vector<plain_record>> the_records_in_messages()
{
    const std::vector<record> &all = the_records();
    std::vector<std::vector<plain_record>> messages;
    for (std::size_t first = 0; first < all.size(); first += records_of_a_vector) {
        std::vector<plain_record> rows;
        for (std::size_t i = first; i < first + records_of_a_vector; ++i) {
            const record &r = all[i];
            rows.push_back(plain_record{r.id, r.price, r.ok, r.count, r.kind, r.stamp});
        }
        messages.push_back(std::move(rows));
    }
    return messages;
}
void structs_encode_a_vector_of_records(benchmark::State &state)
{
    const std::vector<std::vector<plain_record>> messages = the_records_in_messages();
    std::vector<std::byte> destination;
    for (auto _ : state) {
        for (const std::vector<plain_record> &message : messages) {
            destination.clear();
            cbor::structs::encode(destination, message);
            benchmark::DoNotOptimize(destination.data());
        }
    }
    state.counters["bytes_of_a_record"] = static_cast<double>(destination.size()) / records_of_a_vector;
    state.counters["records"] = static_cast<double>(messages.size() * records_of_a_vector);
}
void glaze_write_cbor_a_vector_of_records(benchmark::State &state)
{
    const std::vector<std::vector<plain_record>> messages = the_records_in_messages();
    std::string destination;
    for (auto _ : state) {
        for (const std::vector<plain_record> &message : messages) {
            destination.clear();
            if (glz::write_cbor(message, destination)) [[unlikely]]
                throw std::logic_error("bench: glaze did not write the message");
            benchmark::DoNotOptimize(destination.data());
        }
    }
    state.counters["bytes_of_a_record"] = static_cast<double>(destination.size()) / records_of_a_vector;
    state.counters["records"] = static_cast<double>(messages.size() * records_of_a_vector);
}

BENCHMARK(schema_encode_into_a_span);
BENCHMARK(schema_encode_into_a_vector);
BENCHMARK(flatbuffers_table_build);
BENCHMARK(flatbuffers_struct_build);
BENCHMARK(schema_encode_a_vector_of_records);
BENCHMARK(flatbuffers_vector_of_structs_build);
BENCHMARK(structs_encode_a_vector_of_records);
BENCHMARK(glaze_write_cbor_a_vector_of_records);
BENCHMARK(flatbuffers_vector_of_structs);
BENCHMARK(flatbuffers_vector_one_field);
BENCHMARK(schema_trusted_one_field_of_each);
BENCHMARK(schema_one_field_by_path);
BENCHMARK(schema_unverified_one_field_by_path);
BENCHMARK(flatbuffers_vector_of_structs_verified);
BENCHMARK(schema_vector_walk);
BENCHMARK(schema_vector_unverified_walk);
BENCHMARK(schema_vector_unverified_walk_by_value);
BENCHMARK(schema_vector_walk_by_value);
BENCHMARK(schema_vector_unverified_walk_with_no_copy);
BENCHMARK(schema_vector_unverified_walk_member_by_member);
BENCHMARK(schema_vector_walk_one_field);
BENCHMARK(schema_vector_unverified_walk_one_field);
BENCHMARK(schema_decode);
BENCHMARK(schema_unverified_decode);
BENCHMARK(flatbuffers_table_verified);
BENCHMARK(flatbuffers_table);
BENCHMARK(flatbuffers_struct_verified);
BENCHMARK(flatbuffers_struct);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
