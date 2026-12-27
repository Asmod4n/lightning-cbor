// The bench that compares cbor::schema with cbor::structs for the two structs of the README.
// sample: an identifier, a time and a measured value; three numbers. sensor: a number, a text and two texts
// in a std::vector. Each struct exists twice with the same members: the one of cbor::schema has a tag number.
// encode writes into one std::vector that keeps its memory. decode reads the whole struct into one value that
// keeps its memory. at_path reads one member: the time of the sample, the second place of the sensor.
// glaze, jsoncons and nlohmann: the same two structs with Glaze 9.1.0, jsoncons 1.5.0 and
// nlohmann/json 3.11.3, each with its defaults and with the call for a struct that its documentation shows.
// jsoncons runs on clang++ only: its headers give a warning on g++ -O2, and a warning is an error here. Each
// row handles count_of_messages messages in one iteration; a row that reads takes each from a block of its
// own.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/doc_end.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <glaze/cbor.hpp>
#include <jsoncons/json.hpp>
#include <jsoncons_ext/cbor/cbor.hpp>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace schema_and_structs
{

struct sample {
    std::uint32_t sensor;
    std::int64_t time;
    double value;
    bool operator==(const sample &) const = default;
};
struct schema_sample {
    std::uint32_t sensor;
    std::int64_t time;
    double value;
    bool operator==(const schema_sample &) const = default;
};
struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
    bool operator==(const sensor &) const = default;
};
struct schema_sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
    bool operator==(const schema_sensor &) const = default;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(sample, sensor, time, value)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(sensor, id, name, places)

} // namespace schema_and_structs
JSONCONS_ALL_MEMBER_TRAITS(schema_and_structs::sample, sensor, time, value)
JSONCONS_ALL_MEMBER_TRAITS(schema_and_structs::sensor, id, name, places)
CBOR_DEFINE_TYPE(schema_and_structs::schema_sample, 40100);
CBOR_DEFINE_TYPE(schema_and_structs::schema_sensor, 40101);

namespace
{
using schema_and_structs::sample, schema_and_structs::schema_sample, schema_and_structs::sensor,
    schema_and_structs::schema_sensor;
constexpr std::size_t count_of_messages = 100;

template <class T> T the_value();
template <> sample the_value<sample>()
{
    return {7, 1766102400, 72.25};
}
template <> schema_sample the_value<schema_sample>()
{
    return {7, 1766102400, 72.25};
}
template <> sensor the_value<sensor>()
{
    return {7, "boiler", {"cellar", "house 3"}};
}
template <> schema_sensor the_value<schema_sensor>()
{
    return {7, "boiler", {"cellar", "house 3"}};
}

void put(std::vector<std::byte> &message, const sample &value)
{
    cbor::structs::encode(message, value);
}
void put(std::vector<std::byte> &message, const sensor &value)
{
    cbor::structs::encode(message, value);
}
void put(std::vector<std::byte> &message, const schema_sample &value)
{
    cbor::schema::encode(message, value);
}
void put(std::vector<std::byte> &message, const schema_sensor &value)
{
    cbor::schema::encode(message, value);
}

cbor::decode_result take(const std::vector<std::byte> &message, sample &value)
{
    return cbor::structs::decode(message, value);
}
cbor::decode_result take(const std::vector<std::byte> &message, sensor &value)
{
    return cbor::structs::decode(message, value);
}
cbor::decode_result take(const std::vector<std::byte> &message, schema_sample &value)
{
    return cbor::schema::decode(message, value);
}
cbor::decode_result take(const std::vector<std::byte> &message, schema_sensor &value)
{
    return cbor::schema::decode(message, value);
}

template <class T> struct one_member;
template <> struct one_member<sample> {
    using type = std::int64_t;
    static cbor::decode_result take(const std::vector<std::byte> &message, type &member)
    {
        return cbor::structs::at_path<"$.time">(message, member);
    }
    static type of(const sample &value) { return value.time; }
};
template <> struct one_member<schema_sample> {
    using type = std::int64_t;
    static cbor::decode_result take(const std::vector<std::byte> &message, type &member)
    {
        return cbor::schema::at_path<"$.time", schema_sample>(message, member);
    }
    static type of(const schema_sample &value) { return value.time; }
};
template <> struct one_member<sensor> {
    using type = std::string;
    static cbor::decode_result take(const std::vector<std::byte> &message, type &member)
    {
        return cbor::structs::at_path<"$.places[1]">(message, member);
    }
    static type of(const sensor &value) { return value.places.back(); }
};
template <> struct one_member<schema_sensor> {
    using type = std::string;
    static cbor::decode_result take(const std::vector<std::byte> &message, type &member)
    {
        return cbor::schema::at_path<"$.places[1]", schema_sensor>(message, member);
    }
    static type of(const schema_sensor &value) { return value.places.back(); }
};

template <class T> void encode(benchmark::State &state)
{
    const T value = the_value<T>();
    std::vector<std::byte> message;
    put(message, value);
    for (auto _ : state) {
        for (std::size_t i = 0; i < count_of_messages; ++i) {
            message.clear();
            put(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

template <class T> std::vector<std::vector<std::byte>> the_messages()
{
    std::vector<std::byte> message;
    put(message, the_value<T>());
    return std::vector<std::vector<std::byte>>(count_of_messages, message);
}

template <class T> void decode(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<T>();
    T read{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = take(message, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (read != the_value<T>())
        throw std::logic_error("bench: the values are not the ones that were written");
}

// A read by cbor::schema of a message that this program wrote itself: the heads are not compared.
template <class T> void unverified_decode(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<T>();
    T read{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = cbor::schema::unverified_decode(message, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (read != the_value<T>())
        throw std::logic_error("bench: the values are not the ones that were written");
}

template <class T, cbor::path_expression path> void unverified_at_path(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<T>();
    typename one_member<T>::type member{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = cbor::schema::unverified_at_path<path, T>(message, member);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(member);
        }
    }
    if (member != one_member<T>::of(the_value<T>()))
        throw std::logic_error("bench: the member is not the one that was written");
}

// Writes the first member, a number, in place.
template <class T, cbor::path_expression path> void replace_at_path(benchmark::State &state)
{
    std::vector<std::vector<std::byte>> all = the_messages<T>();
    std::uint32_t number = 0;
    for (auto _ : state) {
        for (std::vector<std::byte> &message : all) {
            const cbor::decode_result result = cbor::schema::replace_at_path<path, T>(message, ++number);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(message);
        }
    }
    std::uint32_t last = 0;
    const cbor::decode_result result = cbor::schema::at_path<path, T>(all.back(), last);
    if (!result || last != number)
        throw std::logic_error("bench: the member is not the one that was written");
}

template <class T> void doc_end(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<T>();
    for (auto _ : state) {
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = cbor::doc_end(message);
            if (!result || result.offset != message.size()) [[unlikely]]
                throw std::logic_error("bench: the end of a message is wrong");
            std::size_t end = result.offset;
            benchmark::DoNotOptimize(end);
        }
    }
}

template <class T> void at_path(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<T>();
    typename one_member<T>::type member{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = one_member<T>::take(message, member);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(member);
        }
    }
    if (member != one_member<T>::of(the_value<T>()))
        throw std::logic_error("bench: the member is not the one that was written");
}

struct glaze_library {
    using buffer = std::string;
    template <class T> static void put(buffer &message, const T &value)
    {
        if (glz::write_cbor(value, message)) [[unlikely]]
            throw std::logic_error("bench: glaze refused a value");
    }
    template <class T> static void take(const buffer &message, T &value)
    {
        if (glz::read_cbor(value, message)) [[unlikely]]
            throw std::logic_error("bench: glaze refused a message");
    }
};
struct jsoncons_library {
    using buffer = std::vector<std::uint8_t>;
    template <class T> static void put(buffer &message, const T &value)
    {
        message.clear();
        jsoncons::cbor::encode_cbor(value, message);
    }
    template <class T> static void take(const buffer &message, T &value)
    {
        value = jsoncons::cbor::decode_cbor<T>(message);
    }
};
struct nlohmann_library {
    using buffer = std::vector<std::uint8_t>;
    template <class T> static void put(buffer &message, const T &value)
    {
        message.clear();
        nlohmann::json::to_cbor(nlohmann::json(value), message);
    }
    template <class T> static void take(const buffer &message, T &value)
    {
        nlohmann::json::from_cbor(message).get_to(value);
    }
};

template <class Library, class T> void encode_with(benchmark::State &state)
{
    const T value = the_value<T>();
    typename Library::buffer message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count_of_messages; ++i) {
            Library::put(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

template <class Library, class T> void decode_with(benchmark::State &state)
{
    typename Library::buffer message;
    Library::put(message, the_value<T>());
    const std::vector<typename Library::buffer> all(count_of_messages, message);
    T read{};
    for (auto _ : state) {
        for (const typename Library::buffer &each : all) {
            Library::take(each, read);
            benchmark::DoNotOptimize(read);
        }
    }
    if (read != the_value<T>())
        throw std::logic_error("bench: the values are not the ones that were written");
}

BENCHMARK(encode_with<glaze_library, sample>)->Name("glaze_sample_encode");
BENCHMARK(decode_with<glaze_library, sample>)->Name("glaze_sample_decode");
BENCHMARK(encode_with<glaze_library, sensor>)->Name("glaze_sensor_encode");
BENCHMARK(decode_with<glaze_library, sensor>)->Name("glaze_sensor_decode");
#ifdef __clang__
BENCHMARK(encode_with<jsoncons_library, sample>)->Name("jsoncons_sample_encode");
BENCHMARK(decode_with<jsoncons_library, sample>)->Name("jsoncons_sample_decode");
BENCHMARK(encode_with<jsoncons_library, sensor>)->Name("jsoncons_sensor_encode");
BENCHMARK(decode_with<jsoncons_library, sensor>)->Name("jsoncons_sensor_decode");
#endif
BENCHMARK(encode_with<nlohmann_library, sample>)->Name("nlohmann_sample_encode");
BENCHMARK(decode_with<nlohmann_library, sample>)->Name("nlohmann_sample_decode");
BENCHMARK(encode_with<nlohmann_library, sensor>)->Name("nlohmann_sensor_encode");
BENCHMARK(decode_with<nlohmann_library, sensor>)->Name("nlohmann_sensor_decode");
BENCHMARK(encode<schema_sample>)->Name("schema_sample_encode");
BENCHMARK(encode<sample>)->Name("structs_sample_encode");
BENCHMARK(decode<schema_sample>)->Name("schema_sample_decode");
BENCHMARK(decode<sample>)->Name("structs_sample_decode");
BENCHMARK(at_path<schema_sample>)->Name("schema_sample_at_path");
BENCHMARK(at_path<sample>)->Name("structs_sample_at_path");
BENCHMARK(encode<schema_sensor>)->Name("schema_sensor_encode");
BENCHMARK(encode<sensor>)->Name("structs_sensor_encode");
BENCHMARK(decode<schema_sensor>)->Name("schema_sensor_decode");
BENCHMARK(decode<sensor>)->Name("structs_sensor_decode");
BENCHMARK(at_path<schema_sensor>)->Name("schema_sensor_at_path");
BENCHMARK(at_path<sensor>)->Name("structs_sensor_at_path");
BENCHMARK(unverified_decode<schema_sample>)->Name("schema_sample_unverified_decode");
BENCHMARK(unverified_decode<schema_sensor>)->Name("schema_sensor_unverified_decode");
BENCHMARK(unverified_at_path<schema_sample, "$.time">)->Name("schema_sample_unverified_at_path");
BENCHMARK(unverified_at_path<schema_sensor, "$.places[1]">)->Name("schema_sensor_unverified_at_path");
BENCHMARK(replace_at_path<schema_sample, "$.sensor">)->Name("schema_sample_replace_at_path");
BENCHMARK(replace_at_path<schema_sensor, "$.id">)->Name("schema_sensor_replace_at_path");
BENCHMARK(doc_end<sample>)->Name("structs_sample_doc_end");
BENCHMARK(doc_end<sensor>)->Name("structs_sensor_doc_end");
BENCHMARK(doc_end<schema_sample>)->Name("schema_sample_doc_end");
BENCHMARK(doc_end<schema_sensor>)->Name("schema_sensor_doc_end");

} // namespace

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
