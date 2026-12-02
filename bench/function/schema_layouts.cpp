// A hypothesis for cbor::schema: four ways to write 1000 records as one CBOR data item that a plain CBOR
// decoder reads, and what each costs to read. A record is uint32 id, float64 price, bool ok, uint32 count,
// uint16 kind and a text name of 21 bytes. Every reader checks each bound and each head that it uses.
// map: an array of maps with text keys, as cbor::structs writes it today.
// rows: an array of rows; a row is an array of seven items whose heads all have one fixed width, so every
//   row is 34 bytes; the name is an offset and a length into one text after the rows.
// columns: one typed array of RFC 8746 for each member (tags 69, 70 and 86, little endian), a byte string of
//   bools, and for the names a typed array of offsets and one text.
// raw: one byte string that holds the records as the bytes of a C++ struct of 32 bytes, and one text.
// _one_field reads the count of record 500 of each message. _all_records reads every record of each message
// into a std::vector. _sum_of_a_column adds the count of every record.
// Each iteration reads every message of a buffer of COLD_BYTES bytes.
#include <benchmark/benchmark.h>
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using bytes = std::span<const std::byte>;
using cbor::detail::major_type;

constexpr std::uint32_t records_of_a_message = 1000;
constexpr std::uint32_t the_record_that_is_read = 500;
constexpr std::uint32_t step_of_the_id = 7919;
constexpr std::uint16_t kinds = 9;
constexpr std::string_view the_name = "a name of some length";

struct record {
    std::uint32_t id;
    double price;
    bool ok;
    std::uint32_t count;
    std::uint16_t kind;
    std::string_view name;
};

struct raw_record {
    double price;
    std::uint32_t id;
    std::uint32_t count;
    std::uint32_t offset_of_the_name;
    std::uint32_t size_of_the_name;
    std::uint16_t kind;
    std::uint8_t ok;
    std::array<std::uint8_t, 5> unused;
};
static_assert(sizeof(raw_record) == 32);

record the_record(std::uint32_t i)
{
    return {i * step_of_the_id, 1.5 + i, i % 2 == 0, i, static_cast<std::uint16_t>(i % kinds), the_name};
}

std::size_t cold_bytes()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given}));
}

bool take(bytes from, std::uint64_t offset, std::uint64_t count, bytes &part)
{
    if (offset > from.size() || count > from.size() - offset) [[unlikely]]
        return false;
    part = from.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(count));
    return true;
}

template <class T> T little_endian(bytes exact)
{
    std::array<std::byte, sizeof(T)> copy{};
    std::ranges::copy(exact.first<sizeof(T)>(), copy.begin());
    return std::bit_cast<T>(copy);
}

template <std::unsigned_integral T> T network_byte_order(bytes exact)
{
    return std::byteswap(little_endian<T>(exact));
}

template <class T> void put_little_endian(std::vector<std::byte> &out, T value)
{
    out.append_range(std::bit_cast<std::array<std::byte, sizeof(T)>>(value));
}

template <std::unsigned_integral T> void put_head(std::vector<std::byte> &out, major_type major, T argument)
{
    out.append_range(cbor::detail::head_in_native_width(major, argument));
}

void put_tag(std::vector<std::byte> &out, std::uint8_t number)
{
    out.append_range(cbor::detail::head_in_shortest_form(major_type::tag, number).used());
}

constexpr std::uint8_t tag_of_uint16_little_endian = 69;
constexpr std::uint8_t tag_of_uint32_little_endian = 70;
constexpr std::uint8_t tag_of_float64_little_endian = 86;
constexpr std::size_t size_of_a_tag_head = 2;
constexpr std::size_t size_of_a_head_of_four = 1 + sizeof(std::uint32_t);
constexpr std::byte head_of_array_of_two{0x82};
constexpr std::byte head_of_array_of_seven{0x87};
constexpr std::byte head_of_array_with_four{0x9a};
constexpr std::byte head_of_bytes_with_four{0x5a};
constexpr std::byte head_of_text_with_four{0x7a};
constexpr std::byte head_of_uint32{0x1a};
constexpr std::byte head_of_uint16{0x19};
constexpr std::byte head_of_float64{0xfb};
constexpr std::byte head_of_false{0xf4};
constexpr std::byte head_of_true{0xf5};
constexpr std::byte head_of_a_tag_in_one_byte{0xd8};

// ---- map ----
std::vector<std::byte> write_map()
{
    std::vector<record> rows;
    for (std::uint32_t i = 0; i < records_of_a_message; ++i)
        rows.push_back(the_record(i));
    std::vector<std::byte> out;
    cbor::structs::encode(out, rows);
    return out;
}
bool map_one_field(bytes message, std::uint32_t &count)
{
    auto r = cbor::path_at<"$[500].count">(message, count);
    return static_cast<bool>(r);
}
bool map_all_records(bytes message, std::vector<record> &rows)
{
    auto r = cbor::structs::decode(message, rows);
    return static_cast<bool>(r);
}

// ---- rows ----
constexpr std::size_t size_of_a_row = 1 + 5 + 9 + 1 + 5 + 3 + 5 + 5;
constexpr std::size_t start_of_the_rows = 1 + size_of_a_head_of_four;
constexpr std::size_t id_in_a_row = 1, price_in_a_row = 6, ok_in_a_row = 15, count_in_a_row = 16, kind_in_a_row = 21,
                      offset_in_a_row = 24, size_in_a_row = 29;

std::vector<std::byte> write_rows()
{
    std::vector<std::byte> out{head_of_array_of_two};
    put_head(out, major_type::array, records_of_a_message);
    std::string names;
    for (std::uint32_t i = 0; i < records_of_a_message; ++i) {
        const record r = the_record(i);
        out.push_back(head_of_array_of_seven);
        put_head(out, major_type::unsigned_integer, r.id);
        out.append_range(cbor::detail::data_item_of(r.price));
        out.push_back(r.ok ? head_of_true : head_of_false);
        put_head(out, major_type::unsigned_integer, r.count);
        put_head(out, major_type::unsigned_integer, r.kind);
        put_head(out, major_type::unsigned_integer, static_cast<std::uint32_t>(names.size()));
        put_head(out, major_type::unsigned_integer, static_cast<std::uint32_t>(r.name.size()));
        names += r.name;
    }
    put_head(out, major_type::text_string, static_cast<std::uint32_t>(names.size()));
    out.append_range(std::as_bytes(std::span{names}));
    return out;
}
bool rows_count(bytes message, std::uint32_t &count)
{
    bytes start;
    if (!take(message, 0, start_of_the_rows, start) || start[0] != head_of_array_of_two ||
        start[1] != head_of_array_with_four) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(start.subspan(2));
    return true;
}
bool rows_one_field(bytes message, std::uint32_t &count)
{
    std::uint32_t rows = 0;
    bytes row;
    if (!rows_count(message, rows) || the_record_that_is_read >= rows ||
        !take(message, start_of_the_rows + std::uint64_t{the_record_that_is_read} * size_of_a_row, size_of_a_row, row) ||
        row[0] != head_of_array_of_seven || row[count_in_a_row] != head_of_uint32) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_row + 1, sizeof(std::uint32_t)));
    return true;
}
bool rows_names(bytes message, std::uint32_t rows, bytes &names)
{
    bytes head;
    const std::uint64_t at = start_of_the_rows + std::uint64_t{rows} * size_of_a_row;
    if (!take(message, at, size_of_a_head_of_four, head) || head[0] != head_of_text_with_four) [[unlikely]]
        return false;
    return take(message, at + size_of_a_head_of_four, network_byte_order<std::uint32_t>(head.subspan(1)), names);
}
bool rows_all_records(bytes message, std::vector<record> &out)
{
    std::uint32_t rows = 0;
    bytes all, names;
    if (!rows_count(message, rows) || !take(message, start_of_the_rows, std::uint64_t{rows} * size_of_a_row, all) ||
        !rows_names(message, rows, names)) [[unlikely]]
        return false;
    out.resize(rows);
    for (record &r : out) {
        const bytes row = all.first<size_of_a_row>();
        all = all.subspan(size_of_a_row);
        const bool ok_is_a_bool = row[ok_in_a_row] == head_of_true || row[ok_in_a_row] == head_of_false;
        bytes name;
        if (row[0] != head_of_array_of_seven || row[id_in_a_row] != head_of_uint32 ||
            row[price_in_a_row] != head_of_float64 || !ok_is_a_bool || row[count_in_a_row] != head_of_uint32 ||
            row[kind_in_a_row] != head_of_uint16 || row[offset_in_a_row] != head_of_uint32 ||
            row[size_in_a_row] != head_of_uint32 ||
            !take(names, network_byte_order<std::uint32_t>(row.subspan(offset_in_a_row + 1, 4)),
                  network_byte_order<std::uint32_t>(row.subspan(size_in_a_row + 1, 4)), name)) [[unlikely]]
            return false;
        r.id = network_byte_order<std::uint32_t>(row.subspan(id_in_a_row + 1, 4));
        r.price = std::bit_cast<double>(network_byte_order<std::uint64_t>(row.subspan(price_in_a_row + 1, 8)));
        r.ok = row[ok_in_a_row] == head_of_true;
        r.count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_row + 1, 4));
        r.kind = network_byte_order<std::uint16_t>(row.subspan(kind_in_a_row + 1, 2));
        r.name = std::string_view{reinterpret_cast<const char *>(name.data()), name.size()};
    }
    return true;
}
bool rows_sum(bytes message, std::uint64_t &sum)
{
    std::uint32_t rows = 0;
    bytes all;
    if (!rows_count(message, rows) || !take(message, start_of_the_rows, std::uint64_t{rows} * size_of_a_row, all)) [[unlikely]]
        return false;
    bool every_head_is_right = true;
    for (std::uint32_t i = 0; i < rows; ++i) {
        const bytes row = all.subspan(std::size_t{i} * size_of_a_row).first<size_of_a_row>();
        every_head_is_right &= row[0] == head_of_array_of_seven && row[count_in_a_row] == head_of_uint32;
        sum += network_byte_order<std::uint32_t>(row.subspan(count_in_a_row + 1, 4));
    }
    return every_head_is_right;
}

// ---- columns ----
std::vector<std::byte> write_columns()
{
    const std::uint32_t n = records_of_a_message;
    std::vector<std::byte> out{head_of_array_of_seven};
    const auto column = [&](std::uint8_t tag, std::uint32_t size, auto &&write) {
        if (tag != 0)
            put_tag(out, tag);
        put_head(out, major_type::byte_string, size);
        for (std::uint32_t i = 0; i < n; ++i)
            write(the_record(i));
    };
    column(tag_of_uint32_little_endian, n * 4, [&](const record &r) { put_little_endian(out, r.id); });
    column(tag_of_float64_little_endian, n * 8, [&](const record &r) { put_little_endian(out, r.price); });
    column(0, n, [&](const record &r) { out.push_back(std::byte{r.ok}); });
    column(tag_of_uint32_little_endian, n * 4, [&](const record &r) { put_little_endian(out, r.count); });
    column(tag_of_uint16_little_endian, n * 2, [&](const record &r) { put_little_endian(out, r.kind); });
    put_tag(out, tag_of_uint32_little_endian);
    put_head(out, major_type::byte_string, (n + 1) * 4);
    std::string names;
    for (std::uint32_t i = 0; i < n; ++i) {
        put_little_endian(out, static_cast<std::uint32_t>(names.size()));
        names += the_record(i).name;
    }
    put_little_endian(out, static_cast<std::uint32_t>(names.size()));
    put_head(out, major_type::text_string, static_cast<std::uint32_t>(names.size()));
    out.append_range(std::as_bytes(std::span{names}));
    return out;
}
// Gives the content of a column at a place, after a check of its tag, its head and its size.
bool column_at(bytes message, std::uint64_t &at, std::uint8_t tag, std::uint64_t size_of_an_element,
               std::uint64_t elements, bool the_size_is_known, bytes &content)
{
    bytes head;
    const std::size_t size_of_the_head = (tag != 0 ? size_of_a_tag_head : 0) + size_of_a_head_of_four;
    if (!take(message, at, size_of_the_head, head)) [[unlikely]]
        return false;
    if (tag != 0) {
        if (head[0] != head_of_a_tag_in_one_byte || head[1] != std::byte{tag}) [[unlikely]]
            return false;
        head = head.subspan(size_of_a_tag_head);
    }
    const std::uint32_t size = network_byte_order<std::uint32_t>(head.subspan(1));
    if (head[0] != head_of_bytes_with_four || (the_size_is_known && size != elements * size_of_an_element)) [[unlikely]]
        return false;
    if (!take(message, at + size_of_the_head, size, content)) [[unlikely]]
        return false;
    at += size_of_the_head + size;
    return true;
}
struct columns {
    std::uint32_t count;
    bytes ids, prices, oks, counts, kinds, offsets, names;
};
bool columns_count(bytes message, std::uint32_t &count, std::uint64_t &at, bytes &ids)
{
    bytes first;
    if (!take(message, 0, 1, first) || first[0] != head_of_array_of_seven) [[unlikely]]
        return false;
    at = 1;
    if (!column_at(message, at, tag_of_uint32_little_endian, 4, 0, false, ids) || ids.size() % 4 != 0) [[unlikely]]
        return false;
    count = static_cast<std::uint32_t>(ids.size() / 4);
    return true;
}
bool columns_one_field(bytes message, std::uint32_t &count)
{
    std::uint32_t n = 0;
    std::uint64_t at = 0;
    bytes ids, counts;
    if (!columns_count(message, n, at, ids) || the_record_that_is_read >= n) [[unlikely]]
        return false;
    // Every size before the column follows from the count, so its place is one sum.
    at += (size_of_a_tag_head + size_of_a_head_of_four + std::uint64_t{n} * 8) + (size_of_a_head_of_four + n);
    if (!column_at(message, at, tag_of_uint32_little_endian, 4, n, true, counts)) [[unlikely]]
        return false;
    count = little_endian<std::uint32_t>(counts.subspan(std::size_t{the_record_that_is_read} * 4, 4));
    return true;
}
bool columns_open(bytes message, columns &c)
{
    std::uint64_t at = 0;
    bytes head;
    if (!columns_count(message, c.count, at, c.ids) ||
        !column_at(message, at, tag_of_float64_little_endian, 8, c.count, true, c.prices) ||
        !column_at(message, at, 0, 1, c.count, true, c.oks) ||
        !column_at(message, at, tag_of_uint32_little_endian, 4, c.count, true, c.counts) ||
        !column_at(message, at, tag_of_uint16_little_endian, 2, c.count, true, c.kinds) ||
        !column_at(message, at, tag_of_uint32_little_endian, 4, std::uint64_t{c.count} + 1, true, c.offsets) ||
        !take(message, at, size_of_a_head_of_four, head) || head[0] != head_of_text_with_four ||
        !take(message, at + size_of_a_head_of_four, network_byte_order<std::uint32_t>(head.subspan(1)), c.names)) [[unlikely]]
        return false;
    return true;
}
bool columns_all_records(bytes message, std::vector<record> &out)
{
    columns c{};
    if (!columns_open(message, c)) [[unlikely]]
        return false;
    out.resize(c.count);
    std::size_t i = 0;
    for (record &r : out) {
        const std::uint32_t start = little_endian<std::uint32_t>(c.offsets.subspan(i * 4, 4));
        const std::uint32_t end = little_endian<std::uint32_t>(c.offsets.subspan(i * 4 + 4, 4));
        const std::uint8_t ok = std::to_integer<std::uint8_t>(c.oks[i]);
        bytes name;
        if (ok > 1 || end < start || !take(c.names, start, end - start, name)) [[unlikely]]
            return false;
        r.id = little_endian<std::uint32_t>(c.ids.subspan(i * 4, 4));
        r.price = little_endian<double>(c.prices.subspan(i * 8, 8));
        r.ok = ok == 1;
        r.count = little_endian<std::uint32_t>(c.counts.subspan(i * 4, 4));
        r.kind = little_endian<std::uint16_t>(c.kinds.subspan(i * 2, 2));
        r.name = std::string_view{reinterpret_cast<const char *>(name.data()), name.size()};
        ++i;
    }
    return true;
}
bool columns_sum(bytes message, std::uint64_t &sum)
{
    std::uint32_t n = 0;
    std::uint64_t at = 0;
    bytes ids, counts;
    if (!columns_count(message, n, at, ids)) [[unlikely]]
        return false;
    at += (size_of_a_tag_head + size_of_a_head_of_four + std::uint64_t{n} * 8) + (size_of_a_head_of_four + n);
    if (!column_at(message, at, tag_of_uint32_little_endian, 4, n, true, counts)) [[unlikely]]
        return false;
    for (std::size_t i = 0; i < n; ++i)
        sum += little_endian<std::uint32_t>(counts.subspan(i * 4, 4));
    return true;
}

// ---- raw ----
std::vector<std::byte> write_raw()
{
    std::vector<std::byte> out{head_of_array_of_two};
    put_head(out, major_type::byte_string, static_cast<std::uint32_t>(records_of_a_message * sizeof(raw_record)));
    std::string names;
    for (std::uint32_t i = 0; i < records_of_a_message; ++i) {
        const record r = the_record(i);
        put_little_endian(out, raw_record{r.price, r.id, r.count, static_cast<std::uint32_t>(names.size()),
                                          static_cast<std::uint32_t>(r.name.size()), r.kind, std::uint8_t{r.ok}, {}});
        names += r.name;
    }
    put_head(out, major_type::text_string, static_cast<std::uint32_t>(names.size()));
    out.append_range(std::as_bytes(std::span{names}));
    return out;
}
bool raw_records(bytes message, bytes &records)
{
    bytes head;
    if (!take(message, 0, start_of_the_rows, head) || head[0] != head_of_array_of_two ||
        head[1] != head_of_bytes_with_four) [[unlikely]]
        return false;
    const std::uint32_t size = network_byte_order<std::uint32_t>(head.subspan(2));
    return size % sizeof(raw_record) == 0 && take(message, start_of_the_rows, size, records);
}
bool raw_one_field(bytes message, std::uint32_t &count)
{
    bytes records, one;
    if (!raw_records(message, records) ||
        !take(records, std::uint64_t{the_record_that_is_read} * sizeof(raw_record), sizeof(raw_record), one)) [[unlikely]]
        return false;
    count = little_endian<raw_record>(one).count;
    return true;
}
bool raw_all_records(bytes message, std::vector<raw_record> &out)
{
    bytes records, head, names;
    if (!raw_records(message, records) ||
        !take(message, start_of_the_rows + records.size(), size_of_a_head_of_four, head) ||
        head[0] != head_of_text_with_four ||
        !take(message, start_of_the_rows + records.size() + size_of_a_head_of_four,
              network_byte_order<std::uint32_t>(head.subspan(1)), names)) [[unlikely]]
        return false;
    out.resize(records.size() / sizeof(raw_record));
    std::ranges::copy(records, std::as_writable_bytes(std::span{out}).begin());
    // The bytes come from a peer: a bool must be 0 or 1, and a name must lie inside the text.
    bool every_record_is_valid = true;
    for (const raw_record &r : out)
        every_record_is_valid &= r.ok <= 1 && r.offset_of_the_name <= names.size() &&
                                 r.size_of_the_name <= names.size() - r.offset_of_the_name;
    return every_record_is_valid;
}
bool raw_sum(bytes message, std::uint64_t &sum)
{
    bytes records;
    if (!raw_records(message, records)) [[unlikely]]
        return false;
    for (std::size_t at = 0; at < records.size(); at += sizeof(raw_record))
        sum += little_endian<raw_record>(records.subspan(at, sizeof(raw_record))).count;
    return true;
}

// ---- the rows of the bench ----
struct input {
    std::vector<std::byte> buffer;
    std::size_t size_of_a_message = 0;
    std::size_t messages = 0;
};
input repeat(const std::vector<std::byte> &message)
{
    input in;
    in.size_of_a_message = message.size();
    const std::size_t wanted = cold_bytes();
    while (in.buffer.size() < wanted) {
        in.buffer.append_range(message);
        ++in.messages;
    }
    return in;
}

template <class Read, class Value> void run(benchmark::State &state, const input &in, Read read, Value value)
{
    std::uint64_t digest = 0;
    for (auto _ : state) {
        for (std::size_t message = 0; message < in.messages; ++message) {
            if (!read(bytes{in.buffer}.subspan(message * in.size_of_a_message, in.size_of_a_message), value)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(value);
        }
        benchmark::DoNotOptimize(digest);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(in.messages));
    state.counters["bytes_of_a_message"] = static_cast<double>(in.size_of_a_message);
}

const input &map_input() { static const input in = repeat(write_map()); return in; }
const input &rows_input() { static const input in = repeat(write_rows()); return in; }
const input &columns_input() { static const input in = repeat(write_columns()); return in; }
const input &raw_input() { static const input in = repeat(write_raw()); return in; }

bool map_sum(bytes message, std::uint64_t &sum)
{
    static std::vector<record> rows;
    if (!map_all_records(message, rows)) [[unlikely]]
        return false;
    for (const record &r : rows)
        sum += r.count;
    return true;
}

void layout_map_one_field(benchmark::State &s) { run(s, map_input(), map_one_field, std::uint32_t{}); }
void layout_rows_one_field(benchmark::State &s) { run(s, rows_input(), rows_one_field, std::uint32_t{}); }
void layout_columns_one_field(benchmark::State &s) { run(s, columns_input(), columns_one_field, std::uint32_t{}); }
void layout_raw_one_field(benchmark::State &s) { run(s, raw_input(), raw_one_field, std::uint32_t{}); }
void layout_map_all_records(benchmark::State &s) { run(s, map_input(), map_all_records, std::vector<record>{}); }
void layout_rows_all_records(benchmark::State &s) { run(s, rows_input(), rows_all_records, std::vector<record>{}); }
void layout_columns_all_records(benchmark::State &s) { run(s, columns_input(), columns_all_records, std::vector<record>{}); }
void layout_raw_all_records(benchmark::State &s) { run(s, raw_input(), raw_all_records, std::vector<raw_record>{}); }
void layout_map_sum_of_a_column(benchmark::State &s) { run(s, map_input(), map_sum, std::uint64_t{}); }
void layout_rows_sum_of_a_column(benchmark::State &s) { run(s, rows_input(), rows_sum, std::uint64_t{}); }
void layout_columns_sum_of_a_column(benchmark::State &s) { run(s, columns_input(), columns_sum, std::uint64_t{}); }
void layout_raw_sum_of_a_column(benchmark::State &s) { run(s, raw_input(), raw_sum, std::uint64_t{}); }

BENCHMARK(layout_map_one_field);
BENCHMARK(layout_rows_one_field);
BENCHMARK(layout_columns_one_field);
BENCHMARK(layout_raw_one_field);
BENCHMARK(layout_map_all_records);
BENCHMARK(layout_rows_all_records);
BENCHMARK(layout_columns_all_records);
BENCHMARK(layout_raw_all_records);
BENCHMARK(layout_map_sum_of_a_column);
BENCHMARK(layout_rows_sum_of_a_column);
BENCHMARK(layout_columns_sum_of_a_column);
BENCHMARK(layout_raw_sum_of_a_column);

}

BENCHMARK_MAIN();
