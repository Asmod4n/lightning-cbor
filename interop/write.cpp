// Prints the items that the library writes for the cases of interop/cases.json whose direction is "write", one
// line "name hex" for each.
#include "types.hpp"

#include <limits>
#include <print>

template <class T> void print_the_item(const char *name, const std::vector<std::byte> &bytes)
{
    std::print("{} ", name);
    for (std::byte b : bytes)
        std::print("{:02x}", std::to_integer<unsigned>(b));
    std::println("");
}

template <class T> void write(const char *name, const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    print_the_item<T>(name, bytes);
}

int main()
{
write("u8_5", std::uint8_t{5});
    write("u64_5", std::uint64_t{5});
    write("u64_max", std::numeric_limits<std::uint64_t>::max());
    write("i8_m1", std::int8_t{-1});
    write("i64_min", std::numeric_limits<std::int64_t>::min());
    write("i32_pos", std::int32_t{70000});
    write("f32", 1.5F);
    write("f64", -0.1);
    write("f64_inf", std::numeric_limits<double>::infinity());
    write("f64_negative_zero", -0.0);
    write("t", true);
    write("f", false);
    write("null", nullptr);
    write("undefined", cbor::undefined);
    write("text", std::string{"h\xc3\xa4llo"});
    write("character", U'\u20ac');
    write("empty_text", std::string{});
    write("bytes", std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{255}});
    write("array_of_texts", std::vector<std::string>{"a", "", "bc"});
    write("nested", std::vector<std::vector<std::string>>{{"a"}, {}});
    write("map_text_keys", std::map<std::string, std::uint32_t>{{"b", 2}, {"a", 1}, {"aa", 3}});
    write("map_int_keys", std::map<std::int32_t, std::string>{{1, "x"}, {-2, "y"}, {300, "z"}});
    write("struct", rec{7, "n", true, std::nullopt});
    write("struct_with_optional", rec{7, "n", false, std::int16_t{-3}});
    write("tagged_struct", tagged_rec{9, "t"});
    write("described_class", described_rec{9, "t"});
    write("tagged_item", label{"lbl"});
    write("elements_struct", elements_rec{9, "t"});
    write("detached_elements", detached_rec{std::nullopt, 9});
    write("member_entries", entries_rec{9, {9, "t"}});
    write("enum", color::blue);
    write("time", std::chrono::sys_seconds{std::chrono::seconds{1363896240}});
    write("date", std::chrono::year_month_day{year{1980} / month{12} / day{8}});
    write("variant_first", std::variant<tagged_rec, other_rec>{tagged_rec{1, "v"}});
    write("variant_second", std::variant<tagged_rec, other_rec>{other_rec{2.5}});
    write("mixed_array", a_mixed_array);
    write("etime_ms", std::chrono::sys_time<std::chrono::milliseconds>{std::chrono::milliseconds{-1500}});
    write("etime_ns", std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::nanoseconds{851042397000000007}});
    write("duration_us", std::chrono::microseconds{2500001});
    write("duration_s", std::chrono::seconds{-90});
    write("typed_array_of_u16", std::vector<std::uint16_t>{1, 515});
    write("typed_array_of_f64", std::vector<double>{1.5, -2.0});
    write("bignum_above_64_bits", static_cast<unsigned_128>(1) << 64);
    write("bignum_below_64_bits", -static_cast<signed_128>(static_cast<unsigned_128>(1) << 64) - 1);
    write("integer_of_128_bits_that_fits_64_bits", static_cast<unsigned_128>(5));
    write("mpz_class_of_300_bits", number_of_300_bits());
    write("negative_mpz_class_of_300_bits", mpz_class{-1 - number_of_300_bits()});
    write("set_of_texts", std::set<std::string>{"b", "a"});
    write("array_of_fixed_count", std::array<std::string, 2>{"a", "b"});
    write("simple_16", cbor::simple_value{std::uint8_t{16}});
    write("simple_255", cbor::simple_value{std::uint8_t{255}});
    write("bytes_of_fixed_count", bytes_from_one_to<4>());
    write("bytes_of_fixed_count_24", bytes_from_one_to<24>());
    std::vector<std::byte> bytes;
    cbor::schema::encode(bytes, a_schema_rec);
    print_the_item<schema_rec>("schema_struct", bytes);
    const schema_rec &rec = a_schema_rec;
    std::vector<std::byte> of_a_deque_and_a_list;
    cbor::schema::encode(of_a_deque_and_a_list,
                         schema_rec_of_a_deque_and_a_list{rec.id, rec.name, rec.motor, {rec.sizes.begin(), rec.sizes.end()},
                                                          rec.stamp, rec.price, rec.paint, rec.built, rec.sold, rec.seats,
                                                          {rec.tags.begin(), rec.tags.end()}});
    print_the_item<schema_rec_of_a_deque_and_a_list>("schema_struct_of_a_deque_and_a_list", of_a_deque_and_a_list);
    std::vector<std::byte> of_spans;
    cbor::schema::encode(of_spans, schema_rec_of_spans{rec.id, rec.name, rec.motor, rec.sizes, rec.stamp, rec.price, rec.paint,
                                                       rec.built, rec.sold, rec.seats, rec.tags});
    print_the_item<schema_rec_of_spans>("schema_struct_of_spans", of_spans);
    const auto &made_by_the_compiler = cbor::structs::encode<a_known_rec>();
    print_the_item<known_rec>("item_made_by_the_compiler", std::vector<std::byte>(made_by_the_compiler.begin(), made_by_the_compiler.end()));
    std::vector<std::byte> of_times;
    cbor::schema::encode(of_times, schema_rec_of_times{std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::nanoseconds{1363896240000000007}},
                                                       std::chrono::sys_time<std::chrono::milliseconds>{std::chrono::milliseconds{-1500}},
                                                       std::chrono::microseconds{2500001}, std::chrono::seconds{-90}});
    print_the_item<schema_rec_of_times>("schema_struct_of_times", of_times);
    std::vector<std::byte> of_a_key;
    cbor::schema::encode(of_a_key, schema_key{7, bytes_from_one_to<24>()});
    print_the_item<schema_key>("schema_struct_with_bytes_of_fixed_count", of_a_key);
}
