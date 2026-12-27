// An internal comparison with FlatBuffers 23.5.26, the package of Debian. The rows of cbor are the ones of
// schema_and_structs.cpp, in the same translation unit. checked: flatbuffers::Verifier reads the message first.
// trusted: nothing is checked. unpack fills a struct with std::string; views reads every member where it lies and
// copies no text. The builder keeps its memory, as the std::vector of cbor does.
#include </bench/function/schema_and_structs.cpp>
#include </others/messages_generated.h>

#include <string_view>
#include <utility>

namespace schema_and_structs
{
// The sensor whose texts point into the message.
struct viewed_sensor {
    std::uint32_t id;
    std::string_view name;
    std::vector<std::string_view> places;
};
} // namespace schema_and_structs
CBOR_DEFINE_TYPE(schema_and_structs::viewed_sensor, 40101);

namespace
{
using schema_and_structs::viewed_sensor;
using flat_bytes = std::vector<std::uint8_t>;

bool holds(const viewed_sensor &read)
{
    const sensor expected = the_value<sensor>();
    return read.id == expected.id && read.name == expected.name && std::ranges::equal(read.places, expected.places);
}

template <bool is_checked> cbor::decode_result read_views(const std::vector<std::byte> &message, viewed_sensor &value)
{
    if constexpr (is_checked)
        return cbor::schema::decode(message, value);
    else
        return cbor::schema::unverified_decode(message, value);
}

template <bool is_checked> void schema_views(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<schema_sensor>();
    viewed_sensor read{};
    for (auto _ : state)
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = read_views<is_checked>(message, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    if (!holds(read))
        throw std::logic_error("bench: the values are not the ones that were written");
}

// The form of cbor::owning, for cbor::schema: the bytes move in and live beside the value. keeps_the_value: the
// std::vector of the value keeps its memory from message to message; else each message starts with a new value, as
// cbor::owning does today. The bytes move out again after the read, so that the next round has them.
struct owner {
    std::vector<std::byte> bytes;
    viewed_sensor value{};
};
template <bool is_checked, bool keeps_the_value> void schema_owning(benchmark::State &state)
{
    std::vector<std::vector<std::byte>> all = the_messages<schema_sensor>();
    owner read;
    for (auto _ : state)
        for (std::vector<std::byte> &message : all) {
            if constexpr (!keeps_the_value)
                read.value = viewed_sensor{};
            read.bytes = std::move(message);
            const cbor::decode_result result = read_views<is_checked>(read.bytes, read.value);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
            message = std::move(read.bytes);
        }
    if (!holds(read.value))
        throw std::logic_error("bench: the values are not the ones that were written");
}

template <bool is_checked> void schema_one_view(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all = the_messages<schema_sensor>();
    std::string_view text;
    for (auto _ : state)
        for (const std::vector<std::byte> &message : all) {
            const cbor::decode_result result = [&] {
                if constexpr (is_checked)
                    return cbor::schema::at_path<"$.places[1]", schema_sensor>(message, text);
                else
                    return cbor::schema::unverified_at_path<"$.places[1]", schema_sensor>(message, text);
            }();
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(text);
        }
    if (text != the_value<sensor>().places.back())
        throw std::logic_error("bench: the member is not the one that was written");
}

void require(bool holds)
{
    if (!holds) [[unlikely]]
        throw std::logic_error("bench: a result is wrong");
}

struct of_the_sample {
    using type = sample;
    using table = flat::sample;
    using object = flat::sampleT;
    static void build(flatbuffers::FlatBufferBuilder &builder, const type &v)
    {
        builder.Finish(flat::Createsample(builder, v.sensor, v.time, v.value));
    }
    static std::int64_t one(const table &t) { return t.time(); }
    static void views(const table &t)
    {
        std::uint32_t sensor = t.sensor();
        std::int64_t time = t.time();
        double value = t.value();
        benchmark::DoNotOptimize(sensor);
        benchmark::DoNotOptimize(time);
        benchmark::DoNotOptimize(value);
    }
    static bool holds(const object &o, const type &v)
    {
        return o.sensor == v.sensor && o.time == v.time && o.value == v.value;
    }
    static bool replace(table &t, std::uint32_t number) { return t.mutate_sensor(number); }
};
struct of_the_sensor {
    using type = sensor;
    using table = flat::sensor;
    using object = flat::sensorT;
    static void build(flatbuffers::FlatBufferBuilder &builder, const type &v)
    {
        const auto name = builder.CreateString(v.name);
        const auto places = builder.CreateVectorOfStrings(v.places);
        builder.Finish(flat::Createsensor(builder, v.id, name, places));
    }
    static std::string_view one(const table &t) { return t.places()->Get(1)->string_view(); }
    static void views(const table &t)
    {
        std::uint32_t id = t.id();
        std::string_view name = t.name()->string_view();
        benchmark::DoNotOptimize(id);
        benchmark::DoNotOptimize(name);
        for (const flatbuffers::String *place : *t.places()) {
            std::string_view text = place->string_view();
            benchmark::DoNotOptimize(text);
        }
    }
    static bool holds(const object &o, const type &v) { return o.id == v.id && o.name == v.name && o.places == v.places; }
    static bool replace(table &t, std::uint32_t number) { return t.mutate_id(number); }
};

template <class Of> std::vector<flat_bytes> flat_messages()
{
    flatbuffers::FlatBufferBuilder builder;
    Of::build(builder, the_value<typename Of::type>());
    const auto message = builder.GetBufferSpan();
    return std::vector<flat_bytes>(count_of_messages, flat_bytes(message.begin(), message.end()));
}
template <class Of> const typename Of::table &checked(const flat_bytes &message)
{
    flatbuffers::Verifier verifier{message.data(), message.size()};
    require(verifier.VerifyBuffer<typename Of::table>(nullptr));
    return *flatbuffers::GetRoot<typename Of::table>(message.data());
}
template <class Of> const typename Of::table &trusted(const flat_bytes &message)
{
    return *flatbuffers::GetRoot<typename Of::table>(message.data());
}

template <class Of> void flat_encode(benchmark::State &state)
{
    const typename Of::type value = the_value<typename Of::type>();
    flatbuffers::FlatBufferBuilder builder;
    for (auto _ : state)
        for (std::size_t i = 0; i < count_of_messages; ++i) {
            builder.Clear();
            Of::build(builder, value);
            std::uint8_t *message = builder.GetBufferPointer();
            benchmark::DoNotOptimize(message);
            benchmark::ClobberMemory();
        }
    state.counters["bytes_of_the_message"] = static_cast<double>(builder.GetSize());
}
template <class Of, auto root> void flat_unpack(benchmark::State &state)
{
    const std::vector<flat_bytes> all = flat_messages<Of>();
    typename Of::object read;
    for (auto _ : state)
        for (const flat_bytes &message : all) {
            root(message).UnPackTo(&read);
            benchmark::DoNotOptimize(read);
        }
    require(Of::holds(read, the_value<typename Of::type>()));
}
template <class Of, auto root> void flat_views(benchmark::State &state)
{
    const std::vector<flat_bytes> all = flat_messages<Of>();
    for (auto _ : state)
        for (const flat_bytes &message : all)
            Of::views(root(message));
}
template <class Of, auto root> void flat_one(benchmark::State &state)
{
    const std::vector<flat_bytes> all = flat_messages<Of>();
    typename one_member<typename Of::type>::type member{};
    for (auto _ : state)
        for (const flat_bytes &message : all) {
            member = Of::one(root(message));
            benchmark::DoNotOptimize(member);
        }
    require(member == one_member<typename Of::type>::of(the_value<typename Of::type>()));
}
template <auto root> void flat_one_view(benchmark::State &state)
{
    const std::vector<flat_bytes> all = flat_messages<of_the_sensor>();
    std::string_view text;
    for (auto _ : state)
        for (const flat_bytes &message : all) {
            text = of_the_sensor::one(root(message));
            benchmark::DoNotOptimize(text);
        }
    require(text == the_value<sensor>().places.back());
}
template <class Of> void flat_replace(benchmark::State &state)
{
    std::vector<flat_bytes> all = flat_messages<Of>();
    std::uint32_t number = 0;
    for (auto _ : state)
        for (flat_bytes &message : all) {
            checked<Of>(message);
            require(Of::replace(*flatbuffers::GetMutableRoot<typename Of::table>(message.data()), ++number));
            benchmark::DoNotOptimize(message);
        }
}

BENCHMARK(schema_views<true>)->Name("schema_sensor_views");
BENCHMARK(schema_views<false>)->Name("schema_sensor_unverified_views");
BENCHMARK(schema_owning<true, true>)->Name("schema_sensor_owning_keeps");
BENCHMARK(schema_owning<false, true>)->Name("schema_sensor_unverified_owning_keeps");
BENCHMARK(schema_owning<true, false>)->Name("schema_sensor_owning_new");
BENCHMARK(schema_owning<false, false>)->Name("schema_sensor_unverified_owning_new");
BENCHMARK(schema_one_view<true>)->Name("schema_sensor_one_view");
BENCHMARK(schema_one_view<false>)->Name("schema_sensor_unverified_one_view");
BENCHMARK(flat_one_view<checked<of_the_sensor>>)->Name("flat_sensor_one_view");
BENCHMARK(flat_one_view<trusted<of_the_sensor>>)->Name("flat_sensor_unverified_one_view");
BENCHMARK(flat_encode<of_the_sample>)->Name("flat_sample_encode");
BENCHMARK(flat_encode<of_the_sensor>)->Name("flat_sensor_encode");
BENCHMARK(flat_unpack<of_the_sample, checked<of_the_sample>>)->Name("flat_sample_decode");
BENCHMARK(flat_unpack<of_the_sensor, checked<of_the_sensor>>)->Name("flat_sensor_decode");
BENCHMARK(flat_unpack<of_the_sample, trusted<of_the_sample>>)->Name("flat_sample_unverified_decode");
BENCHMARK(flat_unpack<of_the_sensor, trusted<of_the_sensor>>)->Name("flat_sensor_unverified_decode");
BENCHMARK(flat_views<of_the_sample, checked<of_the_sample>>)->Name("flat_sample_views");
BENCHMARK(flat_views<of_the_sensor, checked<of_the_sensor>>)->Name("flat_sensor_views");
BENCHMARK(flat_views<of_the_sample, trusted<of_the_sample>>)->Name("flat_sample_unverified_views");
BENCHMARK(flat_views<of_the_sensor, trusted<of_the_sensor>>)->Name("flat_sensor_unverified_views");
BENCHMARK(flat_one<of_the_sample, checked<of_the_sample>>)->Name("flat_sample_at_path");
BENCHMARK(flat_one<of_the_sensor, checked<of_the_sensor>>)->Name("flat_sensor_at_path");
BENCHMARK(flat_one<of_the_sample, trusted<of_the_sample>>)->Name("flat_sample_unverified_at_path");
BENCHMARK(flat_one<of_the_sensor, trusted<of_the_sensor>>)->Name("flat_sensor_unverified_at_path");
BENCHMARK(flat_replace<of_the_sample>)->Name("flat_sample_replace_at_path");
BENCHMARK(flat_replace<of_the_sensor>)->Name("flat_sensor_replace_at_path");
} // namespace
