// The kernel of the bench that runs in a browser. The page calls run_row(row, passes) and takes the time; the
// kernel takes none. A row handles every message of its buffer once in one pass. The messages of a row fill
// bytes_of_the_data bytes, a quarter of a level 1 data cache of 32 KiB, so that they and the value stay
// inside half of it. Each row checks at the end that the last value that it read is the one that was written,
// and stops the program if not.
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace webassembly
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
using one_of_three = std::variant<std::int64_t, std::string, double>;
struct log_entry {
    std::vector<one_of_three> fields;
    std::vector<std::string> places;
    std::uint32_t last;
    bool operator==(const log_entry &) const = default;
};
} // namespace webassembly
CBOR_DEFINE_TYPE(webassembly::schema_sample, 40100);
CBOR_DEFINE_TYPE(webassembly::schema_sensor, 40101);

namespace
{
using namespace webassembly;

constexpr std::size_t bytes_of_the_data = 8192;

void stop_unless(bool holds)
{
    if (!holds) [[unlikely]]
        std::abort();
}

template <class T> void keep(T &value)
{
    asm volatile("" : : "r"(&value) : "memory");
}

template <class T> const T the_value{};
template <> const sample the_value<sample>{7, 1766102400, 72.25};
template <> const schema_sample the_value<schema_sample>{7, 1766102400, 72.25};
template <> const sensor the_value<sensor>{7, "boiler", {"cellar", "house 3"}};
template <> const schema_sensor the_value<schema_sensor>{7, "boiler", {"cellar", "house 3"}};
template <>
const log_entry the_value<log_entry>{
    {std::int64_t{-12}, "started", 0.5, std::int64_t{70000}, "a text of some length", 72.25},
    {"cellar", "house 3"},
    9};

struct with_structs {
    template <class T> static cbor::encode_result put(std::vector<std::byte> &to, const T &value)
    {
        return cbor::structs::encode(to, value);
    }
    template <class T> static cbor::decode_result take(std::span<const std::byte> from, T &value)
    {
        return cbor::structs::decode(from, value);
    }
};
struct with_schema {
    template <class T> static cbor::encode_result put(std::vector<std::byte> &to, const T &value)
    {
        return cbor::schema::encode(to, value);
    }
    template <class T> static cbor::decode_result take(std::span<const std::byte> from, T &value)
    {
        return cbor::schema::decode(from, value);
    }
};
struct with_schema_unverified : with_schema {
    template <class T> static cbor::decode_result take(std::span<const std::byte> from, T &value)
    {
        return cbor::schema::unverified_decode(from, value);
    }
};

template <class With, class T> std::vector<std::byte> the_message()
{
    std::vector<std::byte> message;
    const cbor::encode_result result = With::put(message, the_value<T>);
    stop_unless(result.ec == cbor::errc{});
    return message;
}

template <class With, class T> const std::vector<std::byte> &the_messages()
{
    static const std::vector<std::byte> all = [] {
        const std::vector<std::byte> message = the_message<With, T>();
        std::vector<std::byte> copies;
        while (copies.size() + message.size() <= bytes_of_the_data)
            copies.insert(copies.end(), message.begin(), message.end());
        return copies;
    }();
    return all;
}

template <class With, class T> std::size_t size_of_the_message()
{
    static const std::size_t size = the_message<With, T>().size();
    return size;
}

template <class With, class T> std::uint32_t count_of_the_messages()
{
    return static_cast<std::uint32_t>(the_messages<With, T>().size() / size_of_the_message<With, T>());
}

template <class With, class T, class Take> void for_each_message(std::uint32_t passes, Take take)
{
    const std::span<const std::byte> all{the_messages<With, T>()};
    const std::size_t size = size_of_the_message<With, T>();
    for (std::uint32_t pass = 0; pass < passes; ++pass)
        for (std::size_t at = 0; at < all.size(); at += size)
            take(all.subspan(at, size));
}

template <class With, class T> void encode(std::uint32_t passes)
{
    const std::uint32_t count = count_of_the_messages<With, T>();
    std::vector<std::byte> message;
    for (std::uint32_t pass = 0; pass < passes; ++pass)
        for (std::uint32_t i = 0; i < count; ++i) {
            message.clear();
            const cbor::encode_result result = With::put(message, the_value<T>);
            stop_unless(result.ec == cbor::errc{});
            keep(message);
        }
    stop_unless(message == the_message<With, T>());
}

template <class With, class T> void decode(std::uint32_t passes)
{
    T read{};
    for_each_message<With, T>(passes, [&](std::span<const std::byte> message) {
        const cbor::decode_result result = With::take(message, read);
        stop_unless(result.ec == cbor::errc{});
        keep(read);
    });
    stop_unless(read == the_value<T>);
}

template <class With, class T, class Member, class Take>
void read_a_member(std::uint32_t passes, const Member &expected, Take take)
{
    Member read{};
    for_each_message<With, T>(passes, [&](std::span<const std::byte> message) {
        const cbor::decode_result result = take(message, read);
        stop_unless(result.ec == cbor::errc{});
        keep(read);
    });
    stop_unless(read == expected);
}

void structs_sample_at_path(std::uint32_t passes)
{
    read_a_member<with_structs, sample>(passes, the_value<sample>.time, [](auto from, std::int64_t &to) {
        return cbor::structs::at_path<"$.time">(from, to);
    });
}
void schema_sample_at_path(std::uint32_t passes)
{
    read_a_member<with_schema, schema_sample>(
        passes, the_value<schema_sample>.time,
        [](auto from, std::int64_t &to) { return cbor::schema::at_path<"$.time", schema_sample>(from, to); });
}
void structs_sensor_at_path(std::uint32_t passes)
{
    read_a_member<with_structs, sensor>(
        passes, the_value<sensor>.places.back(),
        [](auto from, std::string &to) { return cbor::structs::at_path<"$.places[1]">(from, to); });
}
void schema_sensor_at_path(std::uint32_t passes)
{
    read_a_member<with_schema, schema_sensor>(
        passes, the_value<schema_sensor>.places.back(), [](auto from, std::string &to) {
            return cbor::schema::at_path<"$.places[1]", schema_sensor>(from, to);
        });
}
void structs_pass_over_the_items(std::uint32_t passes)
{
    read_a_member<with_structs, log_entry>(
        passes, the_value<log_entry>.last,
        [](auto from, std::uint32_t &to) { return cbor::structs::at_path<"$.last">(from, to); });
}
void structs_three_paths(std::uint32_t passes)
{
    std::int64_t number = 0;
    std::string_view place;
    std::uint32_t last = 0;
    for_each_message<with_structs, log_entry>(passes, [&](std::span<const std::byte> message) {
        const cbor::decode_result result =
            cbor::structs::at_path<"$.fields[3]", "$.places[1]", "$.last">(message, number, place, last);
        stop_unless(result.ec == cbor::errc{});
        keep(number);
        keep(place);
        keep(last);
    });
    stop_unless(number == 70000 && place == the_value<log_entry>.places.back() &&
                last == the_value<log_entry>.last);
}

struct row {
    const char *name;
    std::uint32_t (*messages)();
    std::size_t (*size)();
    void (*run)(std::uint32_t passes);
};
template <class With, class T> constexpr row row_of(const char *name, void (*run)(std::uint32_t))
{
    return {name, count_of_the_messages<With, T>, size_of_the_message<With, T>, run};
}
constexpr auto rows = std::to_array<row>({
    row_of<with_structs, sample>("structs_sample_encode", encode<with_structs, sample>),
    row_of<with_structs, sample>("structs_sample_decode", decode<with_structs, sample>),
    row_of<with_structs, sample>("structs_sample_at_path", structs_sample_at_path),
    row_of<with_structs, sensor>("structs_sensor_encode", encode<with_structs, sensor>),
    row_of<with_structs, sensor>("structs_sensor_decode", decode<with_structs, sensor>),
    row_of<with_structs, sensor>("structs_sensor_at_path", structs_sensor_at_path),
    row_of<with_structs, log_entry>("structs_variants_decode", decode<with_structs, log_entry>),
    row_of<with_structs, log_entry>("structs_pass_over_items", structs_pass_over_the_items),
    row_of<with_structs, log_entry>("structs_three_paths", structs_three_paths),
    row_of<with_schema, schema_sample>("schema_sample_encode", encode<with_schema, schema_sample>),
    row_of<with_schema, schema_sample>("schema_sample_decode", decode<with_schema, schema_sample>),
    row_of<with_schema, schema_sample>("schema_sample_unverified_decode",
                                       decode<with_schema_unverified, schema_sample>),
    row_of<with_schema, schema_sample>("schema_sample_at_path", schema_sample_at_path),
    row_of<with_schema, schema_sensor>("schema_sensor_encode", encode<with_schema, schema_sensor>),
    row_of<with_schema, schema_sensor>("schema_sensor_decode", decode<with_schema, schema_sensor>),
    row_of<with_schema, schema_sensor>("schema_sensor_at_path", schema_sensor_at_path),
});
} // namespace

extern "C" {
[[clang::export_name("count_of_rows")]] std::uint32_t count_of_rows()
{
    return rows.size();
}
[[clang::export_name("name_of_row")]] const char *name_of_row(std::uint32_t at)
{
    return rows.at(at).name;
}
[[clang::export_name("messages_of_row")]] std::uint32_t messages_of_row(std::uint32_t at)
{
    return rows.at(at).messages();
}
[[clang::export_name("size_of_a_message_of_row")]] std::size_t size_of_a_message_of_row(std::uint32_t at)
{
    return rows.at(at).size();
}
[[clang::export_name("run_row")]] void run_row(std::uint32_t at, std::uint32_t passes)
{
    rows.at(at).run(passes);
}
}
