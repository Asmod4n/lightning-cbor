// The words of a C++ source with their kind, for the colours of the page and of the editor.
#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct token {
    std::optional<std::string> kind;
    std::string text;
};

inline std::vector<token> tokens_of(std::string_view source)
{
    static constexpr std::array<std::string_view, 12> keywords{"const", "auto", "if", "else", "struct", "int",
                                                               "return", "void", "template", "class", "true", "false"};
    const auto is_a_letter = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    };
    std::vector<token> all;
    const auto add = [&](std::optional<std::string> kind, std::size_t size) {
        if (!all.empty() && all.back().kind == kind)
            all.back().text += source.substr(0, size);
        else
            all.push_back({std::move(kind), std::string{source.substr(0, size)}});
        source.remove_prefix(std::min(size, source.size()));
    };
    while (!source.empty()) {
        if (source.starts_with("//") || source.starts_with("#")) {
            add("comment", std::min(source.find('\n'), source.size()));
        } else if (source.front() == '"') {
            std::size_t end = 1;
            while (end < source.size() && source[end] != '"' && source[end] != '\n')
                end += source[end] == '\\' ? 2 : 1;
            add("text", std::min(end + 1, source.size()));
        } else if (is_a_letter(source.front())) {
            const std::size_t end =
                std::min<std::size_t>(std::ranges::find_if_not(source, is_a_letter) - source.begin(), source.size());
            const std::string_view word = source.substr(0, end);
            if (std::ranges::contains(keywords, word))
                add("keyword", end);
            else if (word.front() >= '0' && word.front() <= '9')
                add("number", end);
            else
                add(std::nullopt, end);
        } else {
            add(std::nullopt, 1);
        }
    }
    return all;
}
