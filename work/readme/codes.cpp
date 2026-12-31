#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/ip.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <array>
#include <map>
#include <optional>
#include <print>
#include <random>
#include <set>
#include <string>
#include <variant>
#include <vector>
struct part {
    std::string name;
    double weight;
};
struct any {
    std::int8_t small;
    std::string name;
    std::u8string text;
    std::vector<part> parts;
    std::map<std::string, int> table;
    std::set<int> numbers;
    std::optional<bool> flag;
    std::variant<int, std::string> either;
    std::chrono::sys_seconds time;
    std::vector<float> values;
    char32_t letter;
};
struct piece {
    std::string name;
    double weight;
};
struct shared {
    std::int8_t small;
    std::string name;
    std::u8string text;
    std::vector<piece> parts;
    std::optional<bool> flag;
    std::variant<int, std::string> either;
    std::chrono::sys_seconds time;
    std::chrono::sys_time<std::chrono::nanoseconds> fine;
    std::vector<float> values;
};
CBOR_DEFINE_TYPE(piece, 40010);
CBOR_DEFINE_TYPE(shared, 40011);
using bytes = std::vector<std::byte>;
std::map<std::string, std::set<cbor::errc>> seen;
void note(const char *function, cbor::decode_result r)
{
    if (r.ec != cbor::errc{})
        seen[function].insert(r.ec);
}
int main()
{
    using namespace std::chrono_literals;
    const std::chrono::sys_seconds time{1798718400s};
    bytes a, b;
    cbor::structs::encode(a, any{1, "n", u8"\u00e4\u00f6", {{"p", 1.5}}, {{"k", 1}, {"l", 2}}, {1, 2}, true, 3, time, {1, 2}, U'x'});
    cbor::schema::encode(b, shared{1, "n", u8"\u00e4\u00f6", {{"p", 1.5}}, true, 3, time, time, {1, 2}});
    std::string edn;
    note("diagnose", cbor::diagnose(edn, a));
    edn += R"( [1.5, IP'192.0.2.1', DT'2026-12-31T12:00:00Z', "\u00e4", h'01', 1e300, <<1>>])";
    std::mt19937 random{1};
    const auto pick = [&](std::size_t end) { return std::uniform_int_distribution<std::size_t>{0, end - 1}(random); };
    const auto changed = [&](auto message) {
        for (std::size_t n = pick(3) + 1; n != 0; --n)
            message[pick(message.size())] = static_cast<typename decltype(message)::value_type>(pick(256));
        if (pick(4) == 0)
            message.resize(pick(message.size()));
        return message;
    };
    for (int n = 0; n < 400000; ++n) {
        const bytes m = changed(a), s = changed(b);
        any v;
        shared w;
        std::string name;
        std::u8string text;
        std::optional<bool> flag;
        note("structs::decode", cbor::structs::decode(m, v));
        note("structs::at_path", cbor::structs::at_path<"$.parts[0].name">(m, name));
        note("structs::at_path", cbor::structs::at_path<"$.text">(m, text));
        note("structs::at_path", cbor::structs::at_path<"$.table">(m, v.table));
        note("schema::decode", cbor::schema::decode(s, w));
        note("schema::unverified_decode", cbor::schema::unverified_decode(s, w));
        note("schema::at_path", cbor::schema::at_path<"$.parts[0].name", shared>(s, name));
        note("schema::at_path", cbor::schema::at_path<"$.text", shared>(s, text));
        note("schema::at_path", cbor::schema::at_path<"$.flag", shared>(s, flag));
        note("schema::at_path", cbor::schema::at_path<"$.fine", shared>(s, w.fine));
        note("schema::at_path", cbor::schema::at_path<"$.either", shared>(s, w.either));
        note("schema::unverified_at_path", cbor::schema::unverified_at_path<"$.parts[0].name", shared>(s, name));
        note("schema::unverified_at_path", cbor::schema::unverified_at_path<"$.flag", shared>(s, flag));
        note("doc_end", cbor::doc_end(m));
        std::string shown;
        if (n % 8 == 0) {
            note("diagnose", cbor::diagnose(shown, m));
            bytes out;
            note("parse_edn", cbor::parse_edn(out, changed(edn)));
        }
        cbor::date_time when;
        note("from_chars", cbor::from_chars(changed(std::string{"2026-12-31T12:00:00Z"}), when));
        cbor::ip_address address;
        note("from_chars", cbor::from_chars(changed(std::string{"192.0.2.1"}), address));
        std::string path = changed(std::string{"$.parts[0].name"});
        note("structs::at_path at run time", cbor::structs::at_path(a, name, path));
        note("structs::at_path at run time", cbor::structs::at_path(m, name, "$.parts[0].name"));
    }
    const std::string deep(200, '['), many = [] { std::string p = "$"; for (int n = 0; n < 40; ++n) p += "[0]"; return p; }();
    const bytes deep_arrays(200, std::byte{0x81});
    std::string shown, name;
    bytes out;
    note("diagnose", cbor::diagnose(shown, deep_arrays));
    note("parse_edn", cbor::parse_edn(out, deep));
    note("structs::at_path at run time", cbor::structs::at_path(a, name, many));
    any v;
    note("structs::decode", cbor::structs::decode(deep_arrays, v));
    for (const auto &[function, codes] : seen)
        for (const cbor::errc code : codes)
            std::println(R"({{"function": "{}", "code": "{}"}})", function,
                         std::error_code{code}.message().substr(0, std::error_code{code}.message().find(':')));
}
