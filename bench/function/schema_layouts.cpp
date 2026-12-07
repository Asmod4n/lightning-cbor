// A hypothesis for cbor::schema: four ways to write 1000 records as one CBOR data item that a plain CBOR
// decoder reads, and what each costs to read. A record is uint32 id, float64 price, bool ok, uint32 count,
// uint16 kind and a text name of 21 bytes. Every reader checks each bound and each head that it uses.
// map: an array of maps with text keys, as cbor::structs writes it today.
// rows: an array of rows; a row is an array of seven items whose heads all have one fixed width, so every
//   row is 34 bytes; the name is an offset and a length into one text after the rows.
// columns: one typed array of RFC 8746 for each member (tags 69, 70 and 86, little endian), a byte string of
//   bools, and for the names a typed array of offsets and one text.
// raw: one byte string that holds the records as the bytes of a C++ struct of 32 bytes, and one text.
// packed: Packed CBOR (draft-ietf-cbor-packed-19, refs/): tag 113 sets up a table whose one entry is the
//   record function, tag 114, with the six names; each record is the argument reference tag 128 around an
//   array of six values with heads of one fixed width, the name as a text; a typed array of RFC 8746 at the
//   end holds the offset of each record. An unpacker gives an array of maps with the names back.
// packed_env: the same without tag 113 and the table, which then comes from the application environment,
//   as section 3 of the draft allows: the handshake.
// undefined_env: as padded_env, filled up with the simple value undefined in the place of a byte string.
// padded and padded_env: Packed CBOR as above with no table of offsets: the name has a capacity of 32 bytes, and
//   a byte string after it fills the record up, so every record is 68 bytes and its place is a product.
// _one_field reads the count of record 500 of each message. _all_records reads every record of each message
// into a std::vector. _sum_of_a_column adds the count of every record.
// image: the bytes of rows, read into a C++ type that is those bytes.
// _bounds_only rows make no check of a head or a value: they check only that what they read lies inside the
// message. The other rows also check that each value has the type that the reader expects.
// Each iteration reads 64 messages that lie one after the other in one buffer; with the map layout that
// buffer is about 4 MiB.
#include "memory_probe.hpp"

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

}
CBOR_DEFINE_TYPE_MEMBERS(record, 2001);
CBOR_DEFINE_TYPE_MEMBERS(raw_record, 2002);
namespace
{

static_assert(sizeof(raw_record) == 32);

record the_record(std::uint32_t i)
{
    return {i * step_of_the_id, 1.5 + i, i % 2 == 0, i, static_cast<std::uint16_t>(i % kinds), the_name};
}

constexpr std::size_t messages_of_a_buffer = 64;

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
    auto r = cbor::at_path<"$[500].count">(message, count);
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
template <bool the_types_are_checked> bool rows_one_field(bytes message, std::uint32_t &count)
{
    std::uint32_t rows = 0;
    bytes row;
    if (!rows_count(message, rows) || the_record_that_is_read >= rows ||
        !take(message, start_of_the_rows + std::uint64_t{the_record_that_is_read} * size_of_a_row, size_of_a_row, row) ||
        (the_types_are_checked && (row[0] != head_of_array_of_seven || row[count_in_a_row] != head_of_uint32))) [[unlikely]]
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
template <bool the_types_are_checked> bool rows_all_records(bytes message, std::vector<record> &out)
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
        if ((the_types_are_checked &&
             (row[0] != head_of_array_of_seven || row[id_in_a_row] != head_of_uint32 ||
              row[price_in_a_row] != head_of_float64 || !ok_is_a_bool || row[count_in_a_row] != head_of_uint32 ||
              row[kind_in_a_row] != head_of_uint16 || row[offset_in_a_row] != head_of_uint32 ||
              row[size_in_a_row] != head_of_uint32)) ||
            !take(names, network_byte_order<std::uint32_t>(row.subspan(offset_in_a_row + 1, 4)),
                  network_byte_order<std::uint32_t>(row.subspan(size_in_a_row + 1, 4)), name)) [[unlikely]]
            return false;
        r.id = network_byte_order<std::uint32_t>(row.subspan(id_in_a_row + 1, 4));
        r.price = std::bit_cast<double>(network_byte_order<std::uint64_t>(row.subspan(price_in_a_row + 1, 8)));
        r.ok = row[ok_in_a_row] == head_of_true;
        r.count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_row + 1, 4));
        r.kind = network_byte_order<std::uint16_t>(row.subspan(kind_in_a_row + 1, 2));
        r.name = std::string_view{cbor::detail::view_as<char>(name)};
    }
    return true;
}
template <bool the_types_are_checked> bool rows_sum(bytes message, std::uint64_t &sum)
{
    std::uint32_t rows = 0;
    bytes all;
    if (!rows_count(message, rows) || !take(message, start_of_the_rows, std::uint64_t{rows} * size_of_a_row, all)) [[unlikely]]
        return false;
    bool every_head_is_right = true;
    for (std::uint32_t i = 0; i < rows; ++i) {
        const bytes row = all.subspan(std::size_t{i} * size_of_a_row).first<size_of_a_row>();
        if constexpr (the_types_are_checked)
            every_head_is_right &= row[0] == head_of_array_of_seven && row[count_in_a_row] == head_of_uint32;
        sum += network_byte_order<std::uint32_t>(row.subspan(count_in_a_row + 1, 4));
    }
    return every_head_is_right;
}

// ---- image ----
// The same bytes as rows. The C++ type of a row is its 34 bytes of CBOR, so a read of all rows is one copy of
// the bytes, and a number is turned from network byte order when the program asks for it.
struct image_of_a_row {
    std::array<std::byte, size_of_a_row> cbor;
    std::uint32_t count() const { return network_byte_order<std::uint32_t>(bytes{cbor}.subspan(count_in_a_row + 1, 4)); }
};

}
CBOR_DEFINE_TYPE_MEMBERS(image_of_a_row, 2003);
namespace
{

static_assert(sizeof(image_of_a_row) == size_of_a_row && alignof(image_of_a_row) == 1);

template <bool the_types_are_checked> bool image_all_records(bytes message, std::vector<image_of_a_row> &out)
{
    std::uint32_t rows = 0;
    bytes all, names;
    if (!rows_count(message, rows) || !take(message, start_of_the_rows, std::uint64_t{rows} * size_of_a_row, all) ||
        !rows_names(message, rows, names)) [[unlikely]]
        return false;
    out.resize(rows);
    std::ranges::copy(all, std::as_writable_bytes(std::span{out}).begin());
    bool every_row_is_right = true;
    if constexpr (the_types_are_checked) {
        for (const image_of_a_row &one : out) {
            const bytes row{one.cbor};
            const bool ok_is_a_bool = row[ok_in_a_row] == head_of_true || row[ok_in_a_row] == head_of_false;
            const std::uint64_t offset = network_byte_order<std::uint32_t>(row.subspan(offset_in_a_row + 1, 4));
            const std::uint64_t size = network_byte_order<std::uint32_t>(row.subspan(size_in_a_row + 1, 4));
            every_row_is_right &= row[0] == head_of_array_of_seven && row[id_in_a_row] == head_of_uint32 &&
                                  row[price_in_a_row] == head_of_float64 && ok_is_a_bool &&
                                  row[count_in_a_row] == head_of_uint32 && row[kind_in_a_row] == head_of_uint16 &&
                                  row[offset_in_a_row] == head_of_uint32 && row[size_in_a_row] == head_of_uint32 &&
                                  offset <= names.size() && size <= names.size() - offset;
        }
    }
    return every_row_is_right;
}
bool image_sum(bytes message, std::uint64_t &sum)
{
    static std::vector<image_of_a_row> rows;
    if (!image_all_records<true>(message, rows)) [[unlikely]]
        return false;
    for (const image_of_a_row &row : rows)
        sum += row.count();
    return true;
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

}
CBOR_DEFINE_TYPE_MEMBERS(columns, 2004);
namespace
{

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
        r.name = std::string_view{cbor::detail::view_as<char>(name)};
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
template <bool the_types_are_checked> bool raw_all_records(bytes message, std::vector<raw_record> &out)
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
    if constexpr (the_types_are_checked) {
        for (const raw_record &r : out)
            every_record_is_valid &= r.ok <= 1 && r.offset_of_the_name <= names.size() &&
                                     r.size_of_the_name <= names.size() - r.offset_of_the_name;
    }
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

// ---- packed ----
constexpr std::uint8_t tag_of_basic_packed_cbor = 113;
constexpr std::uint8_t tag_of_the_record_function = 114;
constexpr std::uint8_t tag_of_the_first_argument_reference = 128;
constexpr std::byte head_of_array_of_one{0x81};
constexpr std::byte head_of_array_of_six{0x86};
constexpr std::array<std::string_view, 6> names_of_the_members{"id", "price", "ok", "count", "kind", "name"};
constexpr std::size_t id_in_a_packed_row = 3, price_in_a_packed_row = 8, ok_in_a_packed_row = 17,
                      count_in_a_packed_row = 18, kind_in_a_packed_row = 23, name_in_a_packed_row = 26,
                      fixed_size_of_a_packed_row = 31;

std::vector<std::byte> table_setup_of_packed()
{
    std::vector<std::byte> out;
    put_tag(out, tag_of_basic_packed_cbor);
    out.push_back(head_of_array_of_two);
    out.push_back(head_of_array_of_one);
    put_tag(out, tag_of_the_record_function);
    out.push_back(head_of_array_of_six);
    for (const std::string_view name : names_of_the_members)
        cbor::structs::encode(out, name);
    return out;
}
std::vector<std::byte> write_packed(bool with_the_table)
{
    std::vector<std::byte> out;
    if (with_the_table)
        out = table_setup_of_packed();
    const std::size_t start = out.size();
    out.push_back(head_of_array_of_two);
    put_head(out, major_type::array, records_of_a_message);
    std::vector<std::uint32_t> offsets;
    for (std::uint32_t i = 0; i < records_of_a_message; ++i) {
        const record r = the_record(i);
        offsets.push_back(static_cast<std::uint32_t>(out.size() - start));
        put_tag(out, tag_of_the_first_argument_reference);
        out.push_back(head_of_array_of_six);
        put_head(out, major_type::unsigned_integer, r.id);
        out.append_range(cbor::detail::data_item_of(r.price));
        out.push_back(r.ok ? head_of_true : head_of_false);
        put_head(out, major_type::unsigned_integer, r.count);
        put_head(out, major_type::unsigned_integer, r.kind);
        put_head(out, major_type::text_string, static_cast<std::uint32_t>(r.name.size()));
        out.append_range(std::as_bytes(std::span{r.name}));
    }
    put_tag(out, tag_of_uint32_little_endian);
    put_head(out, major_type::byte_string, records_of_a_message * 4);
    for (const std::uint32_t offset : offsets)
        put_little_endian(out, offset);
    return out;
}
// Gives the part of the message after the table setup, and checks the setup byte for byte when it is there.
bool packed_rump(bytes message, bool with_the_table, bytes &rump)
{
    if (!with_the_table) {
        rump = message;
        return true;
    }
    static const std::vector<std::byte> setup = table_setup_of_packed();
    bytes found;
    if (!take(message, 0, setup.size(), found) || !std::ranges::equal(found, setup)) [[unlikely]]
        return false;
    rump = message.subspan(setup.size());
    return true;
}
bool packed_open(bytes message, bool with_the_table, bytes &rump, std::uint32_t &count, bytes &offsets)
{
    bytes start, head;
    if (!packed_rump(message, with_the_table, rump) || !take(rump, 0, start_of_the_rows, start) ||
        start[0] != head_of_array_of_two || start[1] != head_of_array_with_four) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(start.subspan(2));
    const std::uint64_t size_of_the_table = size_of_a_tag_head + size_of_a_head_of_four + std::uint64_t{count} * 4;
    if (size_of_the_table > rump.size() ||
        !take(rump, rump.size() - size_of_the_table, size_of_a_tag_head + size_of_a_head_of_four, head) ||
        head[0] != head_of_a_tag_in_one_byte || head[1] != std::byte{tag_of_uint32_little_endian} ||
        head[2] != head_of_bytes_with_four ||
        network_byte_order<std::uint32_t>(head.subspan(size_of_a_tag_head + 1)) != std::uint64_t{count} * 4) [[unlikely]]
        return false;
    offsets = rump.last(static_cast<std::size_t>(std::uint64_t{count} * 4));
    return true;
}
bool packed_row(bytes rump, bytes offsets, std::size_t i, bytes &row)
{
    if (!take(rump, little_endian<std::uint32_t>(offsets.subspan(i * 4, 4)), fixed_size_of_a_packed_row, row) ||
        row[0] != head_of_a_tag_in_one_byte || row[1] != std::byte{tag_of_the_first_argument_reference} ||
        row[2] != head_of_array_of_six) [[unlikely]]
        return false;
    return true;
}
template <bool with_the_table> bool packed_one_field(bytes message, std::uint32_t &count)
{
    bytes rump, offsets, row;
    std::uint32_t n = 0;
    if (!packed_open(message, with_the_table, rump, n, offsets) || the_record_that_is_read >= n ||
        !packed_row(rump, offsets, the_record_that_is_read, row) || row[count_in_a_packed_row] != head_of_uint32) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    return true;
}
template <bool with_the_table> bool packed_all_records(bytes message, std::vector<record> &out)
{
    bytes rump, offsets;
    std::uint32_t n = 0;
    if (!packed_open(message, with_the_table, rump, n, offsets)) [[unlikely]]
        return false;
    out.resize(n);
    std::size_t i = 0;
    for (record &r : out) {
        bytes row, name;
        if (!packed_row(rump, offsets, i, row)) [[unlikely]]
            return false;
        const bool ok_is_a_bool = row[ok_in_a_packed_row] == head_of_true || row[ok_in_a_packed_row] == head_of_false;
        if (row[id_in_a_packed_row] != head_of_uint32 || row[price_in_a_packed_row] != head_of_float64 || !ok_is_a_bool ||
            row[count_in_a_packed_row] != head_of_uint32 || row[kind_in_a_packed_row] != head_of_uint16 ||
            row[name_in_a_packed_row] != head_of_text_with_four ||
            !take(rump, std::uint64_t{little_endian<std::uint32_t>(offsets.subspan(i * 4, 4))} + fixed_size_of_a_packed_row,
                  network_byte_order<std::uint32_t>(row.subspan(name_in_a_packed_row + 1, 4)), name)) [[unlikely]]
            return false;
        r.id = network_byte_order<std::uint32_t>(row.subspan(id_in_a_packed_row + 1, 4));
        r.price = std::bit_cast<double>(network_byte_order<std::uint64_t>(row.subspan(price_in_a_packed_row + 1, 8)));
        r.ok = row[ok_in_a_packed_row] == head_of_true;
        r.count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
        r.kind = network_byte_order<std::uint16_t>(row.subspan(kind_in_a_packed_row + 1, 2));
        r.name = std::string_view{cbor::detail::view_as<char>(name)};
        ++i;
    }
    return true;
}
template <bool with_the_table> bool packed_sum(bytes message, std::uint64_t &sum)
{
    bytes rump, offsets;
    std::uint32_t n = 0;
    if (!packed_open(message, with_the_table, rump, n, offsets)) [[unlikely]]
        return false;
    for (std::size_t i = 0; i < n; ++i) {
        bytes row;
        if (!packed_row(rump, offsets, i, row) || row[count_in_a_packed_row] != head_of_uint32) [[unlikely]]
            return false;
        sum += network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    }
    return true;
}

// ---- padded ----
constexpr std::size_t capacity_of_a_name = 32;
constexpr std::byte head_of_array_of_seven_values{0x87};
constexpr std::size_t size_of_a_padded_row =
    fixed_size_of_a_packed_row + capacity_of_a_name + size_of_a_head_of_four;

std::vector<std::byte> write_padded(bool with_the_table)
{
    std::vector<std::byte> out;
    if (with_the_table)
        out = table_setup_of_packed();
    out.push_back(head_of_array_of_one);
    put_head(out, major_type::array, records_of_a_message);
    for (std::uint32_t i = 0; i < records_of_a_message; ++i) {
        const record r = the_record(i);
        put_tag(out, tag_of_the_first_argument_reference);
        out.push_back(head_of_array_of_seven_values);
        put_head(out, major_type::unsigned_integer, r.id);
        out.append_range(cbor::detail::data_item_of(r.price));
        out.push_back(r.ok ? head_of_true : head_of_false);
        put_head(out, major_type::unsigned_integer, r.count);
        put_head(out, major_type::unsigned_integer, r.kind);
        put_head(out, major_type::text_string, static_cast<std::uint32_t>(r.name.size()));
        out.append_range(std::as_bytes(std::span{r.name}));
        const auto filler = static_cast<std::uint32_t>(capacity_of_a_name - r.name.size());
        put_head(out, major_type::byte_string, filler);
        out.resize(out.size() + filler);
    }
    return out;
}
bool padded_open(bytes message, bool with_the_table, bytes &rows, std::uint32_t &count)
{
    bytes rump, start;
    if (!packed_rump(message, with_the_table, rump) || !take(rump, 0, start_of_the_rows, start) ||
        start[0] != head_of_array_of_one || start[1] != head_of_array_with_four) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(start.subspan(2));
    return take(rump, start_of_the_rows, std::uint64_t{count} * size_of_a_padded_row, rows);
}
bool padded_row(bytes rows, std::size_t i, bytes &row)
{
    row = rows.subspan(i * size_of_a_padded_row).first<size_of_a_padded_row>();
    return row[0] == head_of_a_tag_in_one_byte && row[1] == std::byte{tag_of_the_first_argument_reference} &&
           row[2] == head_of_array_of_seven_values;
}
template <bool with_the_table> bool padded_one_field(bytes message, std::uint32_t &count)
{
    bytes rows, row;
    std::uint32_t n = 0;
    if (!padded_open(message, with_the_table, rows, n) || the_record_that_is_read >= n ||
        !padded_row(rows, the_record_that_is_read, row) || row[count_in_a_packed_row] != head_of_uint32) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    return true;
}
template <bool with_the_table> bool padded_all_records(bytes message, std::vector<record> &out)
{
    bytes rows;
    std::uint32_t n = 0;
    if (!padded_open(message, with_the_table, rows, n)) [[unlikely]]
        return false;
    out.resize(n);
    std::size_t i = 0;
    for (record &r : out) {
        bytes row;
        if (!padded_row(rows, i, row)) [[unlikely]]
            return false;
        const bool ok_is_a_bool = row[ok_in_a_packed_row] == head_of_true || row[ok_in_a_packed_row] == head_of_false;
        const std::uint32_t size_of_the_name = network_byte_order<std::uint32_t>(row.subspan(name_in_a_packed_row + 1, 4));
        if (row[id_in_a_packed_row] != head_of_uint32 || row[price_in_a_packed_row] != head_of_float64 || !ok_is_a_bool ||
            row[count_in_a_packed_row] != head_of_uint32 || row[kind_in_a_packed_row] != head_of_uint16 ||
            row[name_in_a_packed_row] != head_of_text_with_four || size_of_the_name > capacity_of_a_name) [[unlikely]]
            return false;
        r.id = network_byte_order<std::uint32_t>(row.subspan(id_in_a_packed_row + 1, 4));
        r.price = std::bit_cast<double>(network_byte_order<std::uint64_t>(row.subspan(price_in_a_packed_row + 1, 8)));
        r.ok = row[ok_in_a_packed_row] == head_of_true;
        r.count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
        r.kind = network_byte_order<std::uint16_t>(row.subspan(kind_in_a_packed_row + 1, 2));
        r.name = std::string_view{cbor::detail::view_as<char>(row.subspan(fixed_size_of_a_packed_row, size_of_the_name))};
        ++i;
    }
    return true;
}
template <bool with_the_table> bool padded_sum(bytes message, std::uint64_t &sum)
{
    bytes rows;
    std::uint32_t n = 0;
    if (!padded_open(message, with_the_table, rows, n)) [[unlikely]]
        return false;
    bool every_head_is_right = true;
    for (std::size_t i = 0; i < n; ++i) {
        bytes row;
        every_head_is_right &= padded_row(rows, i, row) && row[count_in_a_packed_row] == head_of_uint32;
        sum += network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    }
    return every_head_is_right;
}

// ---- filled with undefined ----
// The same record of one fixed size, filled up with the simple value undefined (one byte each) in the place of
// a byte string: the array of a record then has a head of two bytes with its count, six values and the fillers.
constexpr std::byte head_of_array_with_one{0x98};
constexpr std::byte undefined{0xf7};
constexpr std::size_t one_more_byte_of_head = 1;
constexpr std::size_t count_of_values = 6;
constexpr std::size_t size_of_an_undefined_row = fixed_size_of_a_packed_row + one_more_byte_of_head + capacity_of_a_name;

std::vector<std::byte> write_undefined()
{
    std::vector<std::byte> out{head_of_array_of_one};
    put_head(out, major_type::array, records_of_a_message);
    for (std::uint32_t i = 0; i < records_of_a_message; ++i) {
        const record r = the_record(i);
        const std::size_t fillers = capacity_of_a_name - r.name.size();
        put_tag(out, tag_of_the_first_argument_reference);
        out.push_back(head_of_array_with_one);
        out.push_back(static_cast<std::byte>(count_of_values + fillers));
        put_head(out, major_type::unsigned_integer, r.id);
        out.append_range(cbor::detail::data_item_of(r.price));
        out.push_back(r.ok ? head_of_true : head_of_false);
        put_head(out, major_type::unsigned_integer, r.count);
        put_head(out, major_type::unsigned_integer, r.kind);
        put_head(out, major_type::text_string, static_cast<std::uint32_t>(r.name.size()));
        out.append_range(std::as_bytes(std::span{r.name}));
        out.resize(out.size() + fillers, undefined);
    }
    return out;
}
bool undefined_open(bytes message, bytes &rows, std::uint32_t &count)
{
    bytes start;
    if (!take(message, 0, start_of_the_rows, start) || start[0] != head_of_array_of_one ||
        start[1] != head_of_array_with_four) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(start.subspan(2));
    return take(message, start_of_the_rows, std::uint64_t{count} * size_of_an_undefined_row, rows);
}
// Gives the record without the second byte of its array head, so the places of the values are those of the
// other packed layouts.
bool undefined_row(bytes rows, std::size_t i, bytes &row, std::uint8_t &values)
{
    const bytes whole = rows.subspan(i * size_of_an_undefined_row).first<size_of_an_undefined_row>();
    values = std::to_integer<std::uint8_t>(whole[3]);
    row = whole.subspan(one_more_byte_of_head);
    return whole[0] == head_of_a_tag_in_one_byte && whole[1] == std::byte{tag_of_the_first_argument_reference} &&
           whole[2] == head_of_array_with_one && values >= count_of_values;
}
bool undefined_one_field(bytes message, std::uint32_t &count)
{
    bytes rows, row;
    std::uint32_t n = 0;
    std::uint8_t values = 0;
    if (!undefined_open(message, rows, n) || the_record_that_is_read >= n ||
        !undefined_row(rows, the_record_that_is_read, row, values) || row[count_in_a_packed_row] != head_of_uint32) [[unlikely]]
        return false;
    count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    return true;
}
bool undefined_all_records(bytes message, std::vector<record> &out)
{
    bytes rows;
    std::uint32_t n = 0;
    if (!undefined_open(message, rows, n)) [[unlikely]]
        return false;
    out.resize(n);
    std::size_t i = 0;
    for (record &r : out) {
        bytes row;
        std::uint8_t values = 0;
        if (!undefined_row(rows, i, row, values)) [[unlikely]]
            return false;
        const bool ok_is_a_bool = row[ok_in_a_packed_row] == head_of_true || row[ok_in_a_packed_row] == head_of_false;
        const std::uint32_t size_of_the_name = network_byte_order<std::uint32_t>(row.subspan(name_in_a_packed_row + 1, 4));
        // The count of the array says how many fillers follow the name, so it must agree with the size of the name.
        if (row[id_in_a_packed_row] != head_of_uint32 || row[price_in_a_packed_row] != head_of_float64 || !ok_is_a_bool ||
            row[count_in_a_packed_row] != head_of_uint32 || row[kind_in_a_packed_row] != head_of_uint16 ||
            row[name_in_a_packed_row] != head_of_text_with_four || size_of_the_name > capacity_of_a_name ||
            values != count_of_values + capacity_of_a_name - size_of_the_name) [[unlikely]]
            return false;
        r.id = network_byte_order<std::uint32_t>(row.subspan(id_in_a_packed_row + 1, 4));
        r.price = std::bit_cast<double>(network_byte_order<std::uint64_t>(row.subspan(price_in_a_packed_row + 1, 8)));
        r.ok = row[ok_in_a_packed_row] == head_of_true;
        r.count = network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
        r.kind = network_byte_order<std::uint16_t>(row.subspan(kind_in_a_packed_row + 1, 2));
        r.name = std::string_view{cbor::detail::view_as<char>(row.subspan(fixed_size_of_a_packed_row, size_of_the_name))};
        ++i;
    }
    return true;
}
bool undefined_sum(bytes message, std::uint64_t &sum)
{
    bytes rows;
    std::uint32_t n = 0;
    if (!undefined_open(message, rows, n)) [[unlikely]]
        return false;
    bool every_head_is_right = true;
    for (std::size_t i = 0; i < n; ++i) {
        bytes row;
        std::uint8_t values = 0;
        every_head_is_right &= undefined_row(rows, i, row, values) && row[count_in_a_packed_row] == head_of_uint32;
        sum += network_byte_order<std::uint32_t>(row.subspan(count_in_a_packed_row + 1, 4));
    }
    return every_head_is_right;
}

// ---- the rows of the bench ----
struct input {
    std::vector<std::byte> buffer;
    std::size_t size_of_a_message = 0;
    std::size_t messages = 0;
};

}
CBOR_DEFINE_TYPE_MEMBERS(input, 2005);
namespace
{

input repeat(const std::vector<std::byte> &message)
{
    input in;
    in.size_of_a_message = message.size();
    // Every layout gets the same count of messages, so the time of an iteration is the time of that count
    // of messages in each row. The largest layout fills COLD_BYTES with it.
    while (in.messages < messages_of_a_buffer) {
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

const input &packed_input() { static const input in = repeat(write_packed(true)); return in; }
const input &packed_env_input() { static const input in = repeat(write_packed(false)); return in; }

const input &padded_input() { static const input in = repeat(write_padded(true)); return in; }
const input &padded_env_input() { static const input in = repeat(write_padded(false)); return in; }

const input &undefined_input() { static const input in = repeat(write_undefined()); return in; }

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
void layout_rows_one_field(benchmark::State &s) { run(s, rows_input(), rows_one_field<true>, std::uint32_t{}); }
void layout_columns_one_field(benchmark::State &s) { run(s, columns_input(), columns_one_field, std::uint32_t{}); }
void layout_raw_one_field(benchmark::State &s) { run(s, raw_input(), raw_one_field, std::uint32_t{}); }
void layout_map_all_records(benchmark::State &s) { run(s, map_input(), map_all_records, std::vector<record>{}); }
void layout_rows_all_records(benchmark::State &s) { run(s, rows_input(), rows_all_records<true>, std::vector<record>{}); }
void layout_columns_all_records(benchmark::State &s) { run(s, columns_input(), columns_all_records, std::vector<record>{}); }
void layout_raw_all_records(benchmark::State &s) { run(s, raw_input(), raw_all_records<true>, std::vector<raw_record>{}); }
void layout_map_sum_of_a_column(benchmark::State &s) { run(s, map_input(), map_sum, std::uint64_t{}); }
void layout_rows_sum_of_a_column(benchmark::State &s) { run(s, rows_input(), rows_sum<true>, std::uint64_t{}); }
void layout_columns_sum_of_a_column(benchmark::State &s) { run(s, columns_input(), columns_sum, std::uint64_t{}); }
void layout_raw_sum_of_a_column(benchmark::State &s) { run(s, raw_input(), raw_sum, std::uint64_t{}); }

void layout_packed_one_field(benchmark::State &s) { run(s, packed_input(), packed_one_field<true>, std::uint32_t{}); }
void layout_packed_env_one_field(benchmark::State &s) { run(s, packed_env_input(), packed_one_field<false>, std::uint32_t{}); }
void layout_packed_all_records(benchmark::State &s) { run(s, packed_input(), packed_all_records<true>, std::vector<record>{}); }
void layout_packed_env_all_records(benchmark::State &s) { run(s, packed_env_input(), packed_all_records<false>, std::vector<record>{}); }
void layout_packed_sum_of_a_column(benchmark::State &s) { run(s, packed_input(), packed_sum<true>, std::uint64_t{}); }
void layout_packed_env_sum_of_a_column(benchmark::State &s) { run(s, packed_env_input(), packed_sum<false>, std::uint64_t{}); }

BENCHMARK(layout_packed_one_field);
BENCHMARK(layout_packed_env_one_field);
BENCHMARK(layout_packed_all_records);
BENCHMARK(layout_packed_env_all_records);
BENCHMARK(layout_packed_sum_of_a_column);
BENCHMARK(layout_packed_env_sum_of_a_column);
void layout_padded_one_field(benchmark::State &s) { run(s, padded_input(), padded_one_field<true>, std::uint32_t{}); }
void layout_padded_env_one_field(benchmark::State &s) { run(s, padded_env_input(), padded_one_field<false>, std::uint32_t{}); }
void layout_padded_all_records(benchmark::State &s) { run(s, padded_input(), padded_all_records<true>, std::vector<record>{}); }
void layout_padded_env_all_records(benchmark::State &s) { run(s, padded_env_input(), padded_all_records<false>, std::vector<record>{}); }
void layout_padded_sum_of_a_column(benchmark::State &s) { run(s, padded_input(), padded_sum<true>, std::uint64_t{}); }
void layout_padded_env_sum_of_a_column(benchmark::State &s) { run(s, padded_env_input(), padded_sum<false>, std::uint64_t{}); }

BENCHMARK(layout_padded_one_field);
BENCHMARK(layout_padded_env_one_field);
BENCHMARK(layout_padded_all_records);
BENCHMARK(layout_padded_env_all_records);
BENCHMARK(layout_padded_sum_of_a_column);
BENCHMARK(layout_padded_env_sum_of_a_column);
void layout_undefined_env_one_field(benchmark::State &s) { run(s, undefined_input(), undefined_one_field, std::uint32_t{}); }
void layout_undefined_env_all_records(benchmark::State &s) { run(s, undefined_input(), undefined_all_records, std::vector<record>{}); }
void layout_undefined_env_sum_of_a_column(benchmark::State &s) { run(s, undefined_input(), undefined_sum, std::uint64_t{}); }

BENCHMARK(layout_undefined_env_one_field);
BENCHMARK(layout_undefined_env_all_records);
BENCHMARK(layout_undefined_env_sum_of_a_column);
void layout_rows_bounds_only_one_field(benchmark::State &s) { run(s, rows_input(), rows_one_field<false>, std::uint32_t{}); }
void layout_rows_bounds_only_all_records(benchmark::State &s) { run(s, rows_input(), rows_all_records<false>, std::vector<record>{}); }
void layout_rows_bounds_only_sum_of_a_column(benchmark::State &s) { run(s, rows_input(), rows_sum<false>, std::uint64_t{}); }
void layout_raw_bounds_only_all_records(benchmark::State &s) { run(s, raw_input(), raw_all_records<false>, std::vector<raw_record>{}); }

BENCHMARK(layout_rows_bounds_only_one_field);
BENCHMARK(layout_rows_bounds_only_all_records);
BENCHMARK(layout_rows_bounds_only_sum_of_a_column);
BENCHMARK(layout_raw_bounds_only_all_records);
void layout_image_all_records(benchmark::State &s) { run(s, rows_input(), image_all_records<true>, std::vector<image_of_a_row>{}); }
void layout_image_bounds_only_all_records(benchmark::State &s) { run(s, rows_input(), image_all_records<false>, std::vector<image_of_a_row>{}); }
void layout_image_sum_of_a_column(benchmark::State &s) { run(s, rows_input(), image_sum, std::uint64_t{}); }

BENCHMARK(layout_image_all_records);
BENCHMARK(layout_image_bounds_only_all_records);
BENCHMARK(layout_image_sum_of_a_column);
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

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
