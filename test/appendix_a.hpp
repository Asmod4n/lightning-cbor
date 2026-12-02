// The examples of RFC 8949, Appendix A, read from the text of the RFC, so that no test holds a byte of its own.
#ifndef TEST_APPENDIX_A_HPP
#define TEST_APPENDIX_A_HPP

#include <charconv>
#include <cstddef>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

struct example {
    std::string diagnostic;
    std::vector<std::byte> encoded;
};

inline std::string trimmed(const std::string &cell)
{
    const auto first = cell.find_first_not_of(' ');
    const auto last = cell.find_last_not_of(' ');
    return first == std::string::npos ? std::string{} : cell.substr(first, last - first + 1);
}

// A row of the table reads "|diagnostic | 0xhex |". A long example continues on the next row with an empty
// first cell; those rows are joined to the row before them.
inline std::vector<example> examples_of_appendix_a()
{
    std::ifstream text{RFC8949_TEXT};
    std::vector<example> examples;
    bool in_appendix = false;
    for (std::string line; std::getline(text, line);) {
        if (line.starts_with("Appendix A.  Examples"))
            in_appendix = true;
        if (line.starts_with("Appendix B."))
            break;
        const auto left = line.find('|');
        const auto middle = line.find('|', left + 1);
        const auto right = line.rfind('|');
        if (!in_appendix || left == std::string::npos || middle == right)
            continue;
        const std::string diagnostic = trimmed(line.substr(left + 1, middle - left - 1));
        std::string hex = trimmed(line.substr(middle + 1, right - middle - 1));
        if (hex.starts_with("0x")) {
            examples.push_back({diagnostic, {}});
            hex.erase(0, 2);
        } else if (examples.empty() || diagnostic == "Diagnostic") {
            continue;
        } else {
            // The table breaks a long example at a space, and the trim above took that space away.
            examples.back().diagnostic += (examples.back().diagnostic.ends_with(',') ? " " : "") + diagnostic;
        }
        const std::size_t digits_of_a_byte = 2;
        const int base_of_hex = 16;
        for (std::size_t at = 0; at + digits_of_a_byte <= hex.size(); at += digits_of_a_byte) {
            unsigned value = 0;
            const std::string_view digits = std::string_view{hex}.substr(at, digits_of_a_byte);
            std::from_chars(std::to_address(digits.begin()), std::to_address(digits.end()), value, base_of_hex);
            examples.back().encoded.push_back(static_cast<std::byte>(value));
        }
    }
    return examples;
}

#endif
