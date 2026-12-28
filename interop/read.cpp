// Reads the items that another library wrote for the cases of interop/cases.json whose direction is "read", from
// lines "name hex", and prints for each case "name ok" or "name FAIL" with what the library gave.
#include "types.hpp"

#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <limits>
#include <print>
#include <string_view>

std::vector<std::byte> bytes_of_hex(const std::string &hex)
{
    std::vector<std::byte> bytes;
    for (std::size_t at = 0; at + 2 <= hex.size(); at += 2)
        bytes.push_back(static_cast<std::byte>(std::stoul(hex.substr(at, 2), nullptr, 16)));
    return bytes;
}

template <class T> std::function<std::string(const std::vector<std::byte> &)> gives(const T &expected)
{
    return [expected](const std::vector<std::byte> &bytes) {
        T value{};
        auto r = cbor::structs::decode(bytes, value);
        if (!r)
            return std::format("FAIL error {} at {}", static_cast<int>(r.ec), r.offset);
        if (r.offset != bytes.size())
            return std::format("FAIL read {} of {} bytes", r.offset, bytes.size());
        return std::string{value == expected ? "ok" : "FAIL another value"};
    };
}

template <class T> std::function<std::string(const std::vector<std::byte> &)> is_refused_as(cbor::errc code)
{
    return [code](const std::vector<std::byte> &bytes) {
        T value{};
        auto r = cbor::structs::decode(bytes, value);
        return r.ec == code ? std::string{"ok refused"} : std::format("FAIL error {} at {}", static_cast<int>(r.ec), r.offset);
    };
}

std::function<std::string(const std::vector<std::byte> &)> holds_the_content_of_17_bytes(bool is_negative)
{
    return [is_negative](const std::vector<std::byte> &bytes) {
        cbor::owning<cbor::bignum> number;
        auto r = cbor::structs::decode(std::vector<std::byte>{bytes}, number);
        const cbor::bignum_content *content = std::get_if<cbor::bignum_content>(&number->value());
        const std::size_t count_of_the_number = 17;
        const bool is_right = r && content && content->is_negative == is_negative &&
                              content->bytes.size() == count_of_the_number && content->bytes.front() == std::byte{1};
        return std::string{is_right ? "ok" : "FAIL"};
    };
}

int main(int, char **argv)
{
    const std::map<std::string, std::function<std::string(const std::vector<std::byte> &)>> cases{
        {"u0", gives(std::uint8_t{0})},
        {"u23", gives(std::uint8_t{23})},
        {"u24", gives(std::uint8_t{24})},
        {"u255", gives(std::uint8_t{255})},
        {"u256_into_u8", is_refused_as<std::uint8_t>(cbor::errc::result_out_of_range)},
        {"u256", gives(std::uint16_t{256})},
        {"u65536", gives(std::uint32_t{65536})},
        {"u2_32", gives(std::uint64_t{4294967296})},
        {"umax", gives(std::numeric_limits<std::uint64_t>::max())},
        {"small_into_u64", gives(std::uint64_t{5})},
        {"n1", gives(std::int8_t{-1})},
        {"n25", gives(std::int8_t{-25})},
        {"n_min64", gives(std::numeric_limits<std::int64_t>::min())},
        {"n_below_min64", is_refused_as<std::int64_t>(cbor::errc::result_out_of_range)},
        {"pos_into_signed", gives(std::int64_t{1000000})},
        {"neg_into_unsigned", is_refused_as<std::uint32_t>(cbor::errc::incorrect_type)},
        {"bignum_into_u64", is_refused_as<std::uint64_t>(cbor::errc::incorrect_type)},
        {"float_1_5", gives(1.5)},
        {"float_1_5_into_float", gives(1.5F)},
        {"float_0_1", gives(0.1)},
        {"float_0_1_into_float", is_refused_as<float>(cbor::errc::result_out_of_range)},
        {"float_inf", gives(std::numeric_limits<double>::infinity())},
        {"float_into_int", is_refused_as<std::int32_t>(cbor::errc::incorrect_type)},
        {"true", gives(true)},
        {"false", gives(false)},
        {"nil", gives(nullptr)},
        {"undefined", gives(cbor::undefined)},
        {"text", gives(std::string{"h\xc3\xa4llo"})},
        {"text_as_view", [](const std::vector<std::byte> &bytes) {
             cbor::owning<std::string_view> text;
             auto r = cbor::structs::decode(std::vector<std::byte>{bytes}, text);
             return std::string{r && r.offset == bytes.size() && *text == "h\xc3\xa4llo" ? "ok" : "FAIL"};
         }},
        {"character", gives(U'\u20ac')},
        {"bytes", gives(std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{255}})},
        {"bytes_into_text", is_refused_as<std::string>(cbor::errc::incorrect_type)},
        {"array_of_texts", gives(std::vector<std::string>{"a", "", "bc"})},
        {"nested", gives(std::vector<std::vector<std::string>>{{"a"}, {}})},
        {"map_text_keys", gives(std::map<std::string, std::uint32_t>{{"b", 2}, {"a", 1}, {"aa", 3}})},
        {"map_int_keys", gives(std::map<std::int32_t, std::string>{{1, "x"}, {-2, "y"}, {300, "z"}})},
        {"struct_any_key_order", gives(rec{7, "n", true, std::nullopt})},
        {"struct_with_optional", gives(rec{7, "n", false, std::int16_t{-3}})},
        {"struct_with_a_missing_key", is_refused_as<rec>(cbor::errc::key_not_found)},
        {"tagged_struct", gives(tagged_rec{9, "t"})},
        {"described_class", gives(described_rec{9, "t"})},
        {"tagged_struct_with_another_tag", is_refused_as<tagged_rec>(cbor::errc::incorrect_type)},
        {"tagged_item", gives(label{"lbl"})},
        {"elements_struct", gives(elements_rec{9, "t"})},
        {"elements_struct_with_no_tag", gives(elements_rec{9, "t"})},
        {"elements_struct_of_another_count", is_refused_as<elements_rec>(cbor::errc::incorrect_type)},
        {"detached_elements", gives(detached_rec{std::nullopt, 9})},
        {"member_entries", gives(entries_rec{9, {9, "t"}})},
        {"member_entry_with_no_tag", is_refused_as<entries_rec>(cbor::errc::incorrect_type)},
        {"enum", gives(color::blue)},
        {"time_integer", gives(std::chrono::sys_seconds{std::chrono::seconds{1363896240}})},
        {"time_with_a_fraction", is_refused_as<std::chrono::sys_seconds>(cbor::errc::result_out_of_range)},
        {"time_as_a_float_with_no_fraction", gives(std::chrono::sys_seconds{std::chrono::seconds{1363896240}})},
        {"date", gives(std::chrono::year_month_day{year{1980} / month{12} / day{8}})},
        {"self_described", gives(std::string{"x"})},
        {"variant_second", gives(std::variant<tagged_rec, other_rec>{other_rec{2.5}})},
        {"mixed_array", gives(a_mixed_array)},
        {"map_with_a_key_twice", is_refused_as<std::map<std::string, std::uint32_t>>(cbor::errc::duplicate_key)},
        {"undefined_into_null", is_refused_as<std::nullptr_t>(cbor::errc::incorrect_type)},
        {"float_negative_zero", [](const std::vector<std::byte> &bytes) {
             double value = 1.0;
             auto r = cbor::structs::decode(bytes, value);
             return std::string{r && value == 0.0 && std::signbit(value) ? "ok" : "FAIL"};
         }},
        {"float_half", gives(1.5F)},
        {"float_single", gives(1.5)},
        {"etime_shortest", gives(std::chrono::sys_time<std::chrono::milliseconds>{std::chrono::milliseconds{851042397250}})},
        {"etime_with_hints", gives(std::chrono::sys_time<std::chrono::nanoseconds>{std::chrono::seconds{851042397}})},
        {"etime_tai", is_refused_as<std::chrono::sys_time<std::chrono::milliseconds>>(cbor::errc::result_out_of_range)},
        {"etime_decimal_fraction", is_refused_as<std::chrono::sys_time<std::chrono::milliseconds>>(cbor::errc::incorrect_type)},
        {"duration_negative", gives(std::chrono::milliseconds{-1500})},
        {"typed_array_little_endian", gives(std::vector<std::uint16_t>{1, 515})},
        {"typed_array_big_endian", gives(std::vector<std::uint16_t>{1, 515})},
        {"array_of_numbers", gives(std::vector<std::uint16_t>{1, 515})},
        {"typed_array_of_another_type", is_refused_as<std::vector<std::uint16_t>>(cbor::errc::incorrect_type)},
        {"typed_array_with_half_an_element", is_refused_as<std::vector<std::uint16_t>>(cbor::errc::incorrect_type)},
        {"set_with_its_tag", gives(std::set<std::string>{"a", "b"})},
        {"set_with_no_tag", gives(std::set<std::string>{"a", "b"})},
        {"set_with_an_element_twice", is_refused_as<std::set<std::string>>(cbor::errc::duplicate_key)},
        {"array_of_fixed_count", gives(std::array<std::string, 2>{"a", "b"})},
        {"array_of_another_count", is_refused_as<std::array<std::string, 2>>(cbor::errc::incorrect_type)},
        {"simple_16", gives(cbor::simple_value{std::uint8_t{16}})},
        {"simple_255", gives(cbor::simple_value{std::uint8_t{255}})},
        {"bytes_of_fixed_count", gives(bytes_from_one_to<4>())},
        {"bytes_of_another_count", is_refused_as<std::array<std::byte, 4>>(cbor::errc::incorrect_type)},
        {"bignum_above_64_bits", gives(static_cast<unsigned_128>(1) << 64)},
        {"bignum_below_64_bits", gives(-static_cast<signed_128>(static_cast<unsigned_128>(1) << 64) - 1)},
        {"small_integer_into_128_bits", gives(static_cast<signed_128>(-25))},
        {"bignum_of_17_bytes", holds_the_content_of_17_bytes(false)},
        {"mpz_class_of_300_bits", gives(number_of_300_bits())},
        {"negative_mpz_class_of_300_bits", gives(mpz_class{-1 - number_of_300_bits()})},
        {"negative_bignum_of_17_bytes", holds_the_content_of_17_bytes(true)},
        {"bignum_that_fits_128_bits", [](const std::vector<std::byte> &bytes) {
             cbor::owning<cbor::bignum> number;
             auto r = cbor::structs::decode(std::vector<std::byte>{bytes}, number);
             const cbor::unsigned_bignum *value = std::get_if<cbor::unsigned_bignum>(&number->value());
             return std::string{r && value && *value == static_cast<unsigned_128>(1) << 64 ? "ok" : "FAIL"};
         }},
        {"basic_integer_into_a_bignum", [](const std::vector<std::byte> &bytes) {
             cbor::owning<cbor::bignum> number;
             auto r = cbor::structs::decode(std::vector<std::byte>{bytes}, number);
             const cbor::negative_bignum *value = std::get_if<cbor::negative_bignum>(&number->value());
             return std::string{r && value && *value == -25 ? "ok" : "FAIL"};
         }},
        {"path", [](const std::vector<std::byte> &bytes) {
             std::uint32_t id = 0;
             auto r = cbor::structs::at_path<"$.a[1].id">(bytes, id);
             return std::string{r && id == 5 ? "ok" : "FAIL"};
         }},
    };
    std::ifstream in{argv[1]};
    std::string name, hex;
    while (in >> name >> hex) {
        const auto found = cases.find(name);
        std::println("{} {}", name, found == cases.end() ? std::string{"FAIL no such case"} : found->second(bytes_of_hex(hex)));
    }
    for (const auto &[known, check] : cases)
        std::println("case {}", known);
}
