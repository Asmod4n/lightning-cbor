awk '/^```cpp/ { p = 1; next } /^```/ { p = 0 } p' /r/README.md | grep -v '^const .*_result .*;$' > /tmp/all
{
	printf '#include <%s>\n' array chrono map memory_resource print string string_view system_error vector
	grep '^#include' /tmp/all
	awk '/^struct/ { s = 1 } s || /^CBOR_/ { print } /^};/ { s = 0 }' /tmp/all
	echo 'struct texts { std::uint32_t id; std::string name, place, unit; }; CBOR_DEFINE_TYPE(texts, 40101);'
	echo 'struct numbers { std::uint32_t sensor; std::chrono::sys_seconds time; double value; };'
	echo 'int main() {'
	awk '/^struct/ { s = 1 } !s && !/^CBOR_/ && !/^#include/ { print } /^};/ { s = 0 }' /tmp/all
	cat <<'E'
std::string t;
const auto d = cbor::diagnose(t, from_text);
const auto e = cbor::diagnose(t, record);
if (d && e && parsed)
    std::println("{}", t);
std::vector<std::byte> a, b, c;
const texts x{7, "boiler", "cellar", "celsius"};
cbor::structs::encode(a, numbers{7, noon, 72.25});
for (const std::byte one : record)
    std::print("{:02x}", std::to_integer<int>(one));
std::println("");
cbor::structs::encode(b, x);
cbor::schema::encode(c, x);
std::println("sizes: numbers {} {}, texts {} {}", a.size(), record.size(), b.size(), c.size());
sensor s;
const auto cut = cbor::structs::decode(std::span{from_text}.first(9), s);
if (!cut)
    std::println("{} at byte {}", std::error_code{cut.ec}.message(), cut.offset);
}
E
} > /tmp/r.cpp
echo "== $1"
"$@" -Wall -Wextra -O1 -fsanitize=address,undefined -I/w/include -isystem /w/third_party/pfr/include /tmp/r.cpp /w/src/edn.cpp /w/src/parse_edn.cpp /w/src/edn_stream_parser.cpp -o /tmp/g 2>&1 | grep -E 'error|warning'
/tmp/g
