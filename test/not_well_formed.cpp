#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{

// RFC 8949 Appendix F lists, under subkind 1 of the syntax errors, every initial byte with a reserved value
// of the additional information. The list is read from the text of the RFC, so the test holds no byte.
std::vector<std::byte> initial_bytes_with_reserved_additional_information()
{
    std::ifstream text{RFC8949_TEXT};
    std::string list;
    bool in_the_list = false;
    for (std::string line; std::getline(text, line);) {
        const std::string_view title = "Reserved additional information values:";
        if (const auto at = line.find(title); at != std::string::npos) {
            in_the_list = true;
            line.erase(0, at + title.size());
        }
        if (line.contains("Subkind 2"))
            break;
        if (in_the_list)
            list += line;
    }
    std::vector<std::byte> bytes;
    const std::size_t digits_of_a_byte = 2;
    const int base_of_hex = 16;
    for (std::size_t at = list.find_first_not_of(" ,"); at != std::string::npos; at = list.find_first_not_of(" ,", at + digits_of_a_byte)) {
        unsigned value = 0;
        const std::string_view digits = std::string_view{list}.substr(at, digits_of_a_byte);
        std::from_chars(std::to_address(digits.begin()), std::to_address(digits.end()), value, base_of_hex);
        bytes.push_back(static_cast<std::byte>(value));
    }
    return bytes;
}

template <class T> void the_read_says_not_well_formed(const std::vector<std::byte> &encoded)
{
    T value{};
    auto r = cbor::structs::decode(encoded, value);
    CHECK_FALSE(r);
    CHECK(r.ec == cbor::errc::not_well_formed);
    CHECK(r.offset == 0);
}

}

// Three values of the additional information are reserved in each of the eight major types. A decoder that
// took one of them for a length or for a value would read bytes that mean something else. The error code
// not_well_formed exists for this input, so each of the 24 initial bytes must give it, whatever type is read.
TEST_CASE("an initial byte with a reserved additional information is not well-formed, for each one of RFC 8949 Appendix F")
{
    const std::vector<std::byte> initial_bytes = initial_bytes_with_reserved_additional_information();
    const std::size_t major_types = 8;
    const std::size_t reserved_values_of_each = 3;
    REQUIRE(initial_bytes.size() == major_types * reserved_values_of_each);
    for (const std::byte initial_byte : initial_bytes) {
        CAPTURE(std::to_integer<unsigned>(initial_byte));
        const std::vector<std::byte> encoded{initial_byte};
        the_read_says_not_well_formed<std::uint64_t>(encoded);
        the_read_says_not_well_formed<std::int32_t>(encoded);
        the_read_says_not_well_formed<double>(encoded);
        the_read_says_not_well_formed<bool>(encoded);
        the_read_says_not_well_formed<std::string>(encoded);
        the_read_says_not_well_formed<std::vector<std::byte>>(encoded);
        the_read_says_not_well_formed<std::vector<std::string>>(encoded);
        the_read_says_not_well_formed<std::map<std::string, std::string>>(encoded);
        the_read_says_not_well_formed<cbor::tagged_item<1705, std::uint32_t>>(encoded);
    }
}
