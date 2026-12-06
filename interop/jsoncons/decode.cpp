// Reads lines "name hex" and prints "name <the value that jsoncons decoded, in the neutral form>" or
// "name error <text>".
#include <jsoncons/json.hpp>
#include <jsoncons_ext/cbor/cbor.hpp>

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{

std::string hex_of(jsoncons::byte_string_view bytes)
{
    std::string hex;
    jsoncons::bytes_to_base16(bytes.begin(), bytes.end(), hex);
    for (char &digit : hex)
        digit = digit >= 'A' && digit <= 'F' ? static_cast<char>(digit - 'A' + 'a') : digit;
    return hex;
}

std::string json_text_of(std::string_view text)
{
    return jsoncons::ojson(text).to_string();
}

std::string name_of(jsoncons::semantic_tag tag)
{
    std::ostringstream name;
    name << tag;
    return name.str();
}

std::string neutral_without_its_semantic_tag(const jsoncons::ojson &value)
{
    switch (value.type()) {
    case jsoncons::json_type::null:
        return "null";
    case jsoncons::json_type::boolean:
        return value.as_bool() ? "true" : "false";
    case jsoncons::json_type::int64:
        return std::format("{{\"int\": \"{}\"}}", value.as<std::int64_t>());
    case jsoncons::json_type::uint64:
        return std::format("{{\"int\": \"{}\"}}", value.as<std::uint64_t>());
    case jsoncons::json_type::float16:
    case jsoncons::json_type::float64:
        return std::format("{{\"float\": \"{:016x}\"}}", std::bit_cast<std::uint64_t>(value.as_double()));
    case jsoncons::json_type::string:
        return std::format("{{\"tstr\": {}}}", json_text_of(value.as_string_view()));
    case jsoncons::json_type::byte_string:
        return std::format("{{\"bstr\": \"{}\"}}", hex_of(value.as_byte_string_view()));
    case jsoncons::json_type::array:
    case jsoncons::json_type::object:
        break;
    }
    return "{\"unknown\": \"a type that jsoncons/json_type.hpp does not name\"}";
}

std::string neutral(const jsoncons::ojson &value)
{
    const jsoncons::semantic_tag tag = value.tag();
    if (value.is_array() && tag == jsoncons::semantic_tag::none) {
        std::string items;
        for (const jsoncons::ojson &item : value.array_range())
            items += (items.empty() ? "" : ", ") + neutral(item);
        return "{\"array\": [" + items + "]}";
    }
    if (value.is_object() && tag == jsoncons::semantic_tag::none) {
        std::string pairs;
        for (const auto &member : value.object_range())
            pairs += std::format("{}[{{\"tstr\": {}}}, {}]", pairs.empty() ? "" : ", ", json_text_of(member.key()),
                                 neutral(member.value()));
        return "{\"map\": [" + pairs + "]}";
    }
    if (tag == jsoncons::semantic_tag::none)
        return neutral_without_its_semantic_tag(value);
    if (tag == jsoncons::semantic_tag::undefined && value.is_null())
        return "{\"undefined\": true}";
    if (tag == jsoncons::semantic_tag::epoch_second && value.type() == jsoncons::json_type::int64)
        return std::format("{{\"time\": \"{}\"}}", value.as<std::int64_t>());
    if (tag == jsoncons::semantic_tag::epoch_second && value.type() == jsoncons::json_type::uint64)
        return std::format("{{\"time\": \"{}\"}}", value.as<std::uint64_t>());
    if (tag == jsoncons::semantic_tag::epoch_second && value.type() == jsoncons::json_type::float64)
        return std::format("{{\"time\": \"{}\"}}", value.as_double());
    if (tag == jsoncons::semantic_tag::ext && value.is_byte_string())
        return std::format("{{\"tag\": \"{}\", \"value\": {}}}", value.ext_tag(), neutral_without_its_semantic_tag(value));
    if (tag == jsoncons::semantic_tag::bigint)
        return std::format("{{\"int\": \"{}\"}}", value.as<std::string>());
    return std::format("{{\"unknown\": {}}}", json_text_of(name_of(tag) + " " + value.to_string()));
}

std::string line_for(const std::string &name, const std::string &hex)
{
    std::vector<std::uint8_t> bytes;
    if (jsoncons::base16_to_bytes(hex.begin(), hex.end(), bytes).ec != jsoncons::conv_errc{}) [[unlikely]]
        return name + " error the line holds no hex";
    try {
        return name + " " + neutral(jsoncons::cbor::decode_cbor<jsoncons::ojson>(bytes));
    } catch (const jsoncons::ser_error &error) {
        return name + " error " + error.what();
    }
}

} // namespace

int main()
{
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream words(line);
        std::string name;
        std::string hex;
        if (!(words >> name))
            continue;
        if (!(words >> hex))
            std::cout << name << " error the line holds no hex\n";
        else
            std::cout << line_for(name, hex) << '\n';
    }
    return EXIT_SUCCESS;
}
